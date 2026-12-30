// The parts of one turn of the main loop (VulkanEngine::run, vk_engine.cpp) that deal with
// the game rather than with drawing a frame: what the keys do, firing and the
// terrain brush, the simulation steps, and the per-frame upkeep. run() calls them in this
// order, then builds the UI and renders. They were one 900-line stretch of run().
// The input that does not come from the player (autodemo, VIBE_TEST_* hooks): game_loop_test.cpp.

#include "engine/vk_engine.h"
#include "engine/sector_tunnel.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/stair_walk.h"
#include "engine/vk_engine/systems/tunnels.h"
#include "engine/vk_engine/systems/charts.h"
#include "engine/vk_engine/systems/smoke.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/multiplayer.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/combat.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/talk.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/cargo_ship.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/car_sound.h"
#include "engine/vk_engine/systems/tower.h"
#include "engine/vk_engine/systems/voxel.h"
#include "engine/vk_engine/systems/bus_boards.h"
#include "engine/vk_engine/systems/strongbox.h"
#include "engine/vk_engine/systems/rocket.h"
#include "engine/vk_engine/systems/race_game.h"
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/systems/power_station.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/systems/doors.h"
#include "engine/vk_engine/systems/sectors.h"
#include "engine/vk_engine/systems/far_sectors.h"
#include "engine/vk_engine/systems/place_sounds.h"
#include "engine/vk_engine/systems/train_walk.h"
#include "engine/vk_engine/systems/spotting.h"
#include "engine/vk_engine/systems/airfield.h"
#include "engine/vk_engine/systems/speedboats.h"
#include "engine/vk_engine/state/cargo_ship.h"
#include "engine/vk_engine/state/rock_fall.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/game_settings.h"
#include "engine/vk_engine/player/gun_fx_api.h"   // gunfire's look (2026-12-13)
#include <ctime>
#include <filesystem>
#include <system_error>
#include "engine/vk_engine/internal.h"
#include "engine/road_walk.h"
#include "engine/platform_carry.h"
#include "engine/gannet_boats.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/tps.h"
#include "engine/vk_engine/state/airfield.h"
#include "engine/net/net.h"
#include "game/parachute_collision.h"
#include "engine/vk_engine/hud_mode.h"
#include "anim/character_animator.h"
#include "anim/pistol_hold.h"
#include "engine/vk_engine/state/taau.h"
#include "engine/vk_engine/state/voxel.h"
#include "engine/vk_engine/state/sun_shadow.h"
#include "engine/frame_pacer.h"
#include "engine/voxel/voxel_world.h"
#include "game/tri_collision.h"
#include "game/step_ease.h"
#include "game/slope_contact.h"
#include "game/rock_walk.h"
#include "game/weapon_select.h"
#include "engine/audio.h"
#include "engine/world_sound.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/footsteps.h"
#include "engine/gpu_particles.h"
#include "engine/frustum.h"
#include "engine/gltf_loader.h"
#include "engine/cpu_prof.h"
#include "engine/log.h"
#include "engine/texture.h"
#include "engine/window.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"
#include <cstdlib>
#include <VkBootstrap.h>
#include "engine/highway.h"
#include "engine/water_course.h"
#include "engine/region_tile.h"
#include "engine/vk_engine/river_stream.h"
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>
#include <stb_image.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <typeinfo>
#ifndef VIBE_SHADER_DIR
#define VIBE_SHADER_DIR "shaders"
#endif

namespace vibe {

void VulkanEngine::reset_inventory(game::Inventory inventory) {
    inventory_ = inventory;
    holstered_ = !inventory.starter;
    weapon_ = 2;
    flashlight_on_ = false;
    airstrike_click_ = false;
    body_reload_left_ = fire_cooldown_ = recoil_timer_ = muzzle_flash_timer_ = 0.f;
    // Continue with the guns put away. Key 0 must bring back an owned gun.
    for (int w = 2; w <= 4; ++w) if (inventory.has(w)) { weapon_ = w; break; }
    gunfx_reset_player_ammo(inventory);
    log::infof("[inventory] %s, collected weapons %u", inventory.starter ? "starter equipment" : "no kit", inventory.taken);
}

// Key presses and empty magazines can start a reload before the pose catches up to a gun switch.
static float player_reload_duration(gunfx::Gun gun) {
    if (gun == gunfx::Gun::Shotgun) return rook::seconds;
    return gun == gunfx::Gun::Pistol ? anim::pistol::reload_seconds : anim::default_rifle().reload_time;
}

// What the keys and buttons do, once per frame: the menu, edit mode and its brushes, weapon
// choice, reload, aim, fly mode, back to the start - and the view (mouse and look stick).
void VulkanEngine::loop_handle_keys(InputFrame& in, float frame_dt) {
    bool menu_edge = in.menu_key && !prev_menu_key_;
    prev_menu_key_ = in.menu_key;
    // E toggles terrain edit mode (task #201). Edge-detected so a held
    // key doesn't oscillate. Only fires while playing — pressing E in
    // the menu shouldn't drop into edit-mode behind the menu.
    static const auto ar_use = [] {
        std::array<int,2> frames{-1,-1};
        if (const char* s = std::getenv("VIBE_TEST_AR")) std::sscanf(s,"hold,%d,%d",&frames[0],&frames[1]); // hold,first,last holds Use in the AR view
        return frames;
    }();
    if (ar_use[0] >= 0 && int(frame_number_) >= ar_use[0] && int(frame_number_) <= ar_use[1]) in.edit_key = true;
    bool edit_edge = in.edit_key && !prev_edit_key_;
    prev_edit_key_ = in.edit_key;
    if (!tps_) tps_ = new TpsState();
    auto& chute = tps_->chute;
    auto* cabin = airfield_ ? &airfield_->regional : nullptr;
    if (cabin && cabin->passenger && ((mp_ && mp_->health<=0.f) || !globe::current().home ||
        (net_ && net_->role()==net::Role::Client))) cabin->passenger=false;
    const bool use_on_foot = state_==State::Playing && !terrain_edit_mode_ && !fly_mode_ &&
        !sys<RestSys>().seat_busy() && !sys<RestSys>().sleep_busy() && (!mp_ || mp_->health>0.f) && sys<HudSys>().hud_mode()==HudMode::OnFoot;
    if (cabin && edit_edge && use_on_foot && !chute.active && (cabin->passenger ||
        (player_.on_ground && (!net_ || net_->role()!=net::Role::Client) && cabin->inside(player_.position)))) {
        edit_edge=in.edit_key=false;
        if (cabin->can_jump()) {
            cabin->jump(player_.position,player_.velocity);
            prev_player_position_=player_.position;
            player_.on_ground=false;
        } else if (cabin->passenger && cabin->phase==npc::Regional::Stand) {
            cabin->passenger=false;
            cabin->t=std::min(cabin->t,npc::Regional::visit-2);
        } else if (!cabin->passenger && cabin->board(player_.position)) {
            holstered_=true;
            player_.traversal={};
            player_.velocity={};
            player_.crouch_factor=0;
        }
    }
    const bool passenger = cabin && cabin->passenger;
    if (passenger) {
        in.fire=in.fire_held=in.alt_fire_held=in.brush_mode_next=in.edit_key=false;
        edit_edge=false;
    }
    if (chute.active || chute.released || (!fly_mode_ && !player_.on_ground && player_.velocity.y < -2.f)) {
        const auto mode = sys<HudSys>().hud_mode();
        const bool available = !fly_mode_ && !terrain_edit_mode_ && !sys<RestSys>().sleep_busy() && !sys<RestSys>().seat_busy() &&
                               (!mp_ || mp_->health > 0.f) && (mode == HudMode::OnFoot || mode == HudMode::FullScreen);
        if (!available || passenger || player_.on_ground || player_swimming_) chute = {};
        if (available) {
            const auto p = player_.position;
            const float feet = p.y - game::Player::kHalfExtents.y;
            float ground = sys<BodySys>().anim_ground_height(p.x,p.z,feet);
            if (rt_.water_enabled && sys<WaterSys>().water_at(p.x,p.z)) ground = std::max(ground,sys<WaterSys>().water_surface_live(p.x,p.z));
            tps_->chute_height = std::max(0.f,feet-ground);
        }
        tps_->can_deploy = !passenger && use_on_foot &&
            chute.may_open(player_.velocity.y,tps_->chute_height,player_.on_ground,player_swimming_,player_.vault.active);
        if (chute.active && edit_edge && use_on_foot) {
            chute.release();
            tps_->canopy.packed=true;
            edit_edge=in.edit_key=false;
            log::infof("[chute] released at %.1f m",player_.position.y);
        } else if (tps_->can_deploy && edit_edge) {
            chute.deploy(player_.yaw);
            tps_->can_deploy = false;
            tps_->canopy.packed = true;
            body_reload_left_ = 0.f;
            log::infof("[chute] deployed at %.1f m, vertical speed %.1f m/s", player_.position.y, player_.velocity.y);
        }
        if (chute.active) {
            edit_edge = in.edit_key = false;
            in.fire = in.fire_held = in.alt_fire_held = in.brush_mode_next = false;
        }
    } else tps_->can_deploy = false;
    // (at the control house's launch button E presses the button instead)
    // (the editor is a developer's since 2026-12-07: E only uses things unless editor_allowed - settings_types.h)
    const bool may_edit = editor_allowed(game_);
    if (!may_edit && terrain_edit_mode_) terrain_edit_mode_ = false;
    if (sys<CarSeatsSys>().ar_vehicle_input(edit_edge, in.edit_key, frame_dt)) edit_edge = false;
    if (edit_edge && state_ == State::Playing && !(!terrain_edit_mode_ && (sys<RaceGameSys>().minigame_use() || sys<RestSys>().sleep_use() || sys<PilotSys>().pilot_use() || sys<CustodySys>().weapon_pickup_use() || sys<StrongboxSys>().strongbox_use() || sys<TalkSys>().talk_use() || sys<RestSys>().seat_use() || sys<SpottingSys>().spot_use() || sys<PartySys>().party_use() || sys<SpeedboatsSys>().boat_use() || jeep_use() || sys<RocketSys>().rocket_press_button() || sys<PowerStationSys>().stdet_use() || sys<TowerSys>().tower_use() || sys<DoorsSys>().wdoor_use() || sys<SectorsSys>().use())) && may_edit) {
        terrain_edit_mode_ = !terrain_edit_mode_;
        log::infof("[terrain] edit mode %s (E)",
                   terrain_edit_mode_ ? "ON" : "OFF");
    }
    if (in.cam_key && !prev_cam_key_ && state_ == State::Playing) sys<RocketSys>().rocket_toggle_camera();      // C: ride along with the rocket
    prev_cam_key_ = in.cam_key;
    // Digit 9 -> toggle terrain wireframe. Same edge-detect pattern
    // as the E key above. Only fires while playing so a 9 in the
    // pause menu / chat input wouldn't flip it.
    // (fly mode stays as it was through the pause menu)
    // Weapon select: 2 = airstrike tablet, 3 = rifle, 4 = pistol, 5 = Rook.
    // 0 = empty hands, the mouse wheel and the controller's D-pad right go round the ring (game/weapon_select.h).
    {
        static game::PadTapHold pad_next;            // (the controller's tap / hold; one player per machine)
        static bool prev_away = false, prev_next = false, prev_prev = false;
        const int pad = pad_next.step(in.weapon_next && in.using_pad, frame_dt);
        if (inventory_.empty()) {
            holstered_ = true;
        } else if (state_ == State::Playing && !terrain_edit_mode_ && !sys<RestSys>().sleep_busy() && !sys<RestSys>().seat_busy() && !passenger) {
            game::WeaponChoice c{ weapon_, holstered_ };
            const game::WeaponChoice was = c;
            if (in.weapon2 && !prev_weapon_key_[1]) c = game::weapon_pick(c, 1, inventory_);
            if (in.weapon3 && !prev_weapon_key_[2]) c = game::weapon_pick(c, 2, inventory_);
            if (in.weapon4 && !prev_weapon_key_[3]) c = game::weapon_pick(c, 3, inventory_);
            if (in.weapon5 && !prev_weapon_key_[4]) c = game::weapon_pick(c, 4, inventory_);
            if (in.holster && !prev_away) c = game::weapon_toggle_away(c);
            if (in.wheel != 0 && window_->cursor_captured()) c = game::weapon_cycle(c, -in.wheel, inventory_);      // (down: the next)
            if (pad == 1 || (in.weapon_next && !in.using_pad && !prev_next)) c = game::weapon_cycle(c, 1, inventory_);
            if (pad == 2) c = game::weapon_toggle_away(c);
            if (in.weapon_prev && !prev_prev) c = game::weapon_cycle(c, -1, inventory_);
            const bool picked = (in.weapon2 && !prev_weapon_key_[1]) || (in.weapon3 && !prev_weapon_key_[2]) || (in.weapon4 && !prev_weapon_key_[3]) || (in.weapon5 && !prev_weapon_key_[4]);
            if (!(c == was) || picked || (in.holster && !prev_away)) {
                if (!(c == was)) { body_reload_left_ = 0.f; fire_cooldown_ = 0.f; }
                flashlight_on_ = false;                 // (a weapon or empty hands: the torch goes away as well)
                if (!(c == was)) log::infof("[weapon] %s", c.away ? "empty hands" : c.weapon == 1 ? "tablet" : c.weapon == 3 ? "pistol" : c.weapon == 4 ? "Rook" : "rifle");
            }
            weapon_ = c.weapon; holstered_ = c.away;
        }
        prev_away = in.holster; prev_next = in.weapon_next; prev_prev = in.weapon_prev;
    }
    if (static const char* tw = std::getenv("VIBE_TEST_WEAPON"); tw) { inventory_.starter = true; weapon_ = std::clamp(std::atoi(tw), 0, 5); holstered_ = weapon_ == 3; if (holstered_ || weapon_ == 0) weapon_ = 2; else if (weapon_ >= 4) --weapon_; }   // (tests: which weapon is in the hand; 3 = empty hands, 4 = pistol, 5 = Rook)
    prev_weapon_key_[0] = in.weapon1; prev_weapon_key_[1] = in.weapon2; prev_weapon_key_[2] = in.weapon3; prev_weapon_key_[3] = in.weapon4; prev_weapon_key_[4] = in.weapon5;
    const auto selected_gun = gunfx::player_slot(weapon_);
    // R starts a reload only when the magazine has room.
    if (state_ == State::Playing && !terrain_edit_mode_ && in.brush_mode_next && !prev_reload_key_ && gun_in_hand() &&
        body_reload_left_ <= 0.0f && (body_animator_ || gunfx_on()) &&
        !(gunfx_on() && gunfx_player_ammo(selected_gun).full())) {      // (a full magazine: nothing to reload - player/gun_fx.cpp)
        ++body_reload_seq_;
        body_reload_left_ = player_reload_duration(selected_gun);
        if (gunfx::mag_size(selected_gun)) gunfx_reload_begin(0, player_.eye_position(), player_.velocity, body_reload_left_, selected_gun, player_.position.y - 0.9f, true);
    }
    prev_reload_key_ = in.brush_mode_next;
    sys<RestSys>().swim_hands();                      // (no weapon in the hands of somebody who swims: player/swimming.cpp)
    // Right mouse: aim. (Test hook: VIBE_TEST_AIM=1 holds it.)
    static const bool kTestAim = std::getenv("VIBE_TEST_AIM") != nullptr;
    body_aim_ = state_ == State::Playing && !terrain_edit_mode_ && gun_in_hand() && (in.alt_fire_held || kTestAim);
    if (state_ != State::Playing) last_pin_ = game::PlayerInput{};
    sys<BodySys>().tps_keys(in);                      // T: third person; middle mouse: the other shoulder (tps.cpp)
    if (in.fly_key && !prev_fly_key_ && state_ == State::Playing) {
        fly_mode_ = !fly_mode_;
        if (cabin) cabin->passenger=false;
        chute = {};
        player_.velocity = glm::vec3(0.0f);
        if (!fly_mode_) {
            // Landing: if the player ended up inside a wall / post / rock,
            // lift them clear (straight up, in 0.5 m steps) before normal
            // collision takes over again.
            sys<PropsSys>().rebuild_tick_aabbs();
            for (int k = 0; k < 80; ++k) {
                const auto box = player_.shape();
                bool inside = false;
                for (const auto& a : tick_aabbs_)
                    if (collision::aabb_overlap(collision::aabb_translate(box, player_.position), a)) { inside = true; break; }
                if (!inside) break;
                player_.position.y += 0.5f;
            }
        }
        log::infof("[player] fly mode %s", fly_mode_ ? "on" : "off");
    }
    prev_fly_key_ = in.fly_key;
    // H: home. Wherever the flight went (orbit included), back on the ground by the chapel,
    // facing the castle, on foot.
    if (in.home_key && !prev_home_key_ && state_ == State::Playing) {
        fly_mode_ = false;
        sys<ChartsSys>().globe_go_home();
        if (airfield_) airfield_->regional.passenger=false;
        chute = {};
        player_.position = glm::vec3(30.741f, 27.9f, 118.9f);
        player_.velocity = glm::vec3(0.0f);
        player_.yaw = 0.6f;
        player_.pitch = 0.0f;
        prev_player_position_ = player_.position;
        log::info("[home] back to the home spot (H)");
    }
    prev_home_key_ = in.home_key;
    bool wire_edge = in.wireframe_key && !prev_wireframe_key_;
    prev_wireframe_key_ = in.wireframe_key;
    if (wire_edge && state_ == State::Playing) {
        rt_.terrain_wireframe = !rt_.terrain_wireframe;
        log::infof("[terrain] wireframe %s (9)",
                   rt_.terrain_wireframe ? "ON" : "OFF");
    }
    // Hold [ / ] in edit mode to shrink/grow the brush radius
    // (mirrors the common sculpt UX in Blender, Houdini, etc.).
    // 4 m/s rate covers the practical 0.5-50 m clamp in ~12 s; the
    // existing slider in the tools panel still works.
    if (terrain_edit_mode_ && state_ == State::Playing) {
        const float kBrushRate = 4.0f;
        if (in.brush_larger)  terrain_brush_radius_ += kBrushRate * frame_dt;
        if (in.brush_smaller) terrain_brush_radius_ -= kBrushRate * frame_dt;
        terrain_brush_radius_ = std::clamp(terrain_brush_radius_, 0.5f, 50.0f);
    }
    // Q / R cycle brush mode (edge-detected so a held key doesn't spin
    // through every mode each frame). Wraps around the 8-entry enum.
    bool bm_prev_edge = in.brush_mode_prev && !prev_brush_mode_prev_;
    bool bm_next_edge = in.brush_mode_next && !prev_brush_mode_next_;
    prev_brush_mode_prev_ = in.brush_mode_prev;
    prev_brush_mode_next_ = in.brush_mode_next;
    if (terrain_edit_mode_ && state_ == State::Playing &&
        (bm_prev_edge || bm_next_edge)) {
        constexpr int kModeCount = 9;   // matches TerrainBrushMode enum
        int m = static_cast<int>(terrain_brush_mode_);
        // The raymarched terrain cannot be sculpted: skip the height tools there.
        for (int tries = 0; tries < kModeCount; ++tries) {
            m = (m + (bm_next_edge ? 1 : kModeCount - 1)) % kModeCount;
            if (!rt_.terrain_raymarch_enabled || m == 4 || m == 5 || m == 8) break;
        }
        terrain_brush_mode_ = static_cast<TerrainBrushMode>(m);
        static const char* kModeNames[kModeCount] = {
            "Raise", "Lower", "Smooth", "Flatten",
            "GrassAdd", "GrassRemove", "Erode", "ErodeSmooth", "Zones"
        };
        log::infof("[terrain] brush mode -> %s (%s)",
                   kModeNames[m], bm_next_edge ? "R" : "Q");
    }
    // The full map (ui/ui_map.cpp): M opens and closes it; open, it takes Esc too (menu_edge is spent there).
    sys<HudSys>().map_keys(in, menu_edge, frame_dt);
    // The pause menu (ui_pause.cpp): Esc / Start opens it; open, its keys are its own (game/menu_nav.h).
    sys<HudSys>().menu_keys(in, menu_edge, frame_dt);

    // Mouse-look at render rate (low latency). Only when window has focus
    // AND cursor is captured AND we're in Playing state.
    if (state_ == State::Playing && window_->cursor_captured() &&
        window_->has_focus()) {
        float dx = static_cast<float>(in.mouse_dx);
        float dy = static_cast<float>(in.mouse_dy);
        player_.yaw   += dx * game::Player::kMouseSensitivity * rt_.mouse_sens;
        player_.pitch -= dy * game::Player::kMouseSensitivity * rt_.mouse_sens;
        // kHalfPi from engine/vk_engine/internal.h.
        constexpr float kPitchCap = kHalfPi - 0.01f;
        if (player_.pitch >  kPitchCap) player_.pitch =  kPitchCap;
        if (player_.pitch < -kPitchCap) player_.pitch = -kPitchCap;
    }
    // The controller's look stick: an angular speed, so by time (the mouse is a distance).
    if (state_ == State::Playing && window_->has_focus() && (in.look_x != 0.0f || in.look_y != 0.0f)) {
        // (aim assist: slower while the reticle is on or near an enemy - player/aim_assist.cpp)
        const float sp = glm::radians(input_.pad_look_speed) * frame_dt * sys<CombatSys>().aim_assist_look_scale();
        player_.yaw   += in.look_x * sp;
        player_.pitch -= in.look_y * sp * input_.pad_look_ratio_y * (input_.pad_invert_y ? -1.0f : 1.0f);
        constexpr float kPitchCap = kHalfPi - 0.01f;
        player_.pitch = glm::clamp(player_.pitch, -kPitchCap, kPitchCap);
    }
    sys<CombatSys>().aim_assist_tick(in, frame_dt);     // (the controller's aim assist: the snap when the sights go up, the pull, the next frame's friction)
}

// Firing: the weapon's timers, the network's turn, then either the terrain editor's brush
// (edit mode) or the rifle / the airstrike marker.
void VulkanEngine::loop_weapons_and_edit(InputFrame& in, float frame_dt) {
    // Auto-fire: hold LMB, fires at game_.fire_rate_rps. The cooldown
    // accumulates frame_dt so the rate is independent of frame rate.
    // fire_rate_rps == 0 falls back to one-shot-per-click.
    if (fire_cooldown_ > 0.0f) fire_cooldown_ -= frame_dt;
    if (muzzle_flash_timer_ > 0.0f) muzzle_flash_timer_ -= frame_dt;
    gunfx_tick(frame_dt, player_.eye_position());      // (gunfire's look: the flashes age - player/gun_fx.cpp)
    {
        // (the player's magazine well: under and behind the drawn muzzle, in the gun's frame - first or third person)
        const glm::vec4 well(held_muzzle(true) + glm::vec3(0.0f, -0.09f, 0.42f), 1.0f);
        const glm::mat4 gun_world = (tps_ && tps_->on && tps_->body_ok) ? tps_->av.view_inv * tps_->av.weapon_offset
                           : current_frame_view_.inv_view * ((body_animator_ && game_.player_body) ? body_weapon_offset_ : glm::mat4(1.0f));
        const glm::vec3 pw(gun_world * well);
        gunfx_reload_tick(frame_dt, body_reload_left_ > 0.0f && gun_in_hand(), gun_world, pw, [&](int clip, glm::vec3 p, bool local) {
            if (!audio_) return;
            const ClipID c = ClipID(int(ClipID::ReloadFirst) + clip);
            if (local) audio_->play_local(c, 0.55f, 0.025f, 0.04f);
            else if (world_sound_) world_sound_->play_at(c, p, 0.6f, 0.035f, 0.05f);
        }, [&](glm::vec3 p, bool pistol, bool rebound) {
            if (world_sound_) world_sound_->casing(p, pistol, rebound);
        });
    }
    if (recoil_timer_       > 0.0f) recoil_timer_       -= frame_dt;
    sys<CombatSys>().spread_tick(frame_dt);             // the weapon's spread: the cone of the next shot, the crosshair's opening
    sys<MultiplayerSys>().mp_update(frame_dt);              // LAN multiplayer: network, other players' shots, hits
    if (state_ == State::Playing && (window_->cursor_captured() ||
                                       std::getenv("VIBE_TEST_FIRE") || std::getenv("VIBE_TEST_NPC_SHOOT") || std::getenv("VIBE_TEST_PLAY") || std::getenv("VIBE_TEST_LAN_ACT"))) {
        // Raymarch terrain reads FBM directly in the shader — sculpting
        // the heightmap has no visual effect and only triggers wasted
        // chunk rebuilds / BLAS rebuilds / texture uploads.
        if (terrain_edit_mode_) {
            // ---- Phase 4 sculpt path ----
            // Raycast from the eye along the camera forward against
            // the heightfield (Jolt's static body) — works because
            // the heightfield is in NON_MOVING and add_static_heightfield
            // uses the standard collision layer.
            glm::vec3 origin = player_.eye_position();
            glm::vec3 dir    = player_.forward();
            if (physics_) {
                auto rh = physics_->raycast(origin, dir, 400.0f);
                if (rh.hit) {
                    terrain_brush_world_pos_ = rh.position;
                    terrain_brush_has_hit_ = true;
                } else {
                    terrain_brush_has_hit_ = false;
                }
            }
            // (region tiles are sculpted anywhere on the planet: the brush is aimed at the CPU's ground)
            if (sys<TerrainDataSys>().regions_edit_on()) sys<TerrainDataSys>().regions_brush_aim();
            // Height tools only work on the mesh terrain; grass and zone
            // painting work on both renderers.
            const bool zone_tool = terrain_brush_mode_ == TerrainBrushMode::ZonePaint;
            const bool tool_ok = zone_tool || brush_mode_is_grass(terrain_brush_mode_) ||
                                 !rt_.terrain_raymarch_enabled || sys<TerrainDataSys>().regions_edit_on();
            bool sculpt_active = (in.fire_held || in.alt_fire_held) &&
                                  terrain_brush_has_hit_ && tool_ok;
            if (sculpt_active) {
                // Right-click swaps mode to its inverse for the
                // duration of the stroke: Raise↔Lower for the
                // height brush, GrassAdd↔GrassRemove for the grass
                // brush. Smooth / Flatten stay as-is. Restored
                // after the call so the UI shows the user's
                // selected mode on the next frame.
                TerrainBrushMode prev_mode = terrain_brush_mode_;
                if (in.alt_fire_held && !in.fire_held) {
                    if (terrain_brush_mode_ == TerrainBrushMode::Raise) {
                        terrain_brush_mode_ = TerrainBrushMode::Lower;
                    } else if (terrain_brush_mode_ == TerrainBrushMode::GrassAdd) {
                        terrain_brush_mode_ = TerrainBrushMode::GrassRemove;
                    } else if (terrain_brush_mode_ == TerrainBrushMode::Erode) {
                        terrain_brush_mode_ = TerrainBrushMode::ErodeSmooth;
                    }
                }
                if (zone_tool)      // right button erases (back to automatic)
                    sys<PlantsSys>().paint_veg(in.alt_fire_held && !in.fire_held);
                else if (!sys<TerrainDataSys>().regions_brush(frame_dt))          // (a region tile's, when those are being edited: regions.cpp)
                    sys<TerrainDataSys>().apply_terrain_brush(frame_dt);
                terrain_brush_mode_ = prev_mode;
                // CLOD raster reads the heightmap texture, so the
                // stroke shows up via the terrain_height_dirty_
                // re-upload — no per-chunk mesh rebuild needed.
                if (!terrain_stroke_active_) terrain_stroke_active_ = true;
            } else if (terrain_stroke_active_ && !in.fire_held && !in.alt_fire_held) {
                // Mouse-up: heavy refresh (BLAS + Jolt) deferred until
                // here so the stroke itself stays cheap. Grass-only
                // strokes have no dirty bits to consume — the
                // mask reupload already happened the frame the
                // stroke modified the CPU mirror.
                if (sys<TerrainDataSys>().regions_edit_on() && !zone_tool) {
                    sys<TerrainDataSys>().regions_stroke_end();
                } else if (zone_tool) {
                    if (veg_auto_replant_) sys<PlantsSys>().request_paint_apply(false);
                } else if (!brush_mode_is_grass(terrain_brush_mode_)) {
                    sys<TerrainDataSys>().refresh_terrain_blas();
                    sys<TerrainDataSys>().refresh_terrain_collision();
                    // Re-bake the curvature/sky-vis aux for the new
                    // surface (cheap ~100 ms, only at stroke end).
                    vkDeviceWaitIdle(device_);
                    sys<TerrainDataSys>().destroy_terrain_aux_texture();
                    sys<TerrainDataSys>().init_terrain_aux_texture();
                }
                terrain_stroke_active_ = false;
            }
        } else if (flashlight_on_) {
            // Left click: next brightness (4 levels, wrapping to the lowest).
            if (in.fire) {
                flash_level_ = (flash_level_ + 1) % 4;
                if (audio_) audio_->play_local(ClipID::Jump, 0.22f, 0.02f, 1.7f + 0.15f * float(flash_level_));
            }
            airstrike_click_ = false;
        } else if (!game_.weapons_enabled) {
            airstrike_click_ = false;            // game setting: player weapons off
        } else if (!inventory_.has(weapon_) || holstered_ || sys<RestSys>().sleep_busy() || sys<RestSys>().seat_busy() || sys<StrongboxSys>().strongbox_busy()) {
            airstrike_click_ = false;            // empty hands, or lying in a bed: nothing to fire (game/weapon_select.h)
            fire_cooldown_ = 0.0f;
        } else if (weapon_ == 1) {
            // Airstrike tablet: a click marks the ground under the crosshair.
            airstrike_click_ = in.fire;
            fire_cooldown_ = 0.0f;
        } else {
            // The laser fires at the game's rate (0: one bolt per click); the rifle is automatic.
            const auto selected_gun = gunfx::player_slot(weapon_);
            const bool shotgun = selected_gun == gunfx::Gun::Shotgun;
            const bool rifle = weapon_ == 2 || weapon_ == 3 || shotgun;
            float rps = (weapon_ == 3 || shotgun) ? 0.f : rifle ? kRifleRps : std::max(0.0f, game_.fire_rate_rps);
            // RELOADING (2026-12-13, player/gun_fx.cpp): the rifle's magazine is counted - no shot while a reload runs, an
            // empty magazine starts one at the trigger (the animator's reload_seq; the old way a shot ended a reload at once)
            gunfx::Ammo& ammo = gunfx_player_ammo(selected_gun);
            const bool counted = gunfx_on() && ammo.counted();
            if (counted && body_reload_left_ > 0.0f) { in.fire = false; in.fire_held = false; fire_cooldown_ = 0.0f; }
            else if (counted && ammo.empty() && (shotgun ? fire_cooldown_ <= 0.f : in.fire || in.fire_held)) {
                in.fire = false; in.fire_held = false; fire_cooldown_ = 0.0f;
                ++body_reload_seq_;
                body_reload_left_ = player_reload_duration(selected_gun);
                gunfx_reload_begin(0, player_.eye_position(), player_.velocity, body_reload_left_, selected_gun, player_.position.y - 0.9f, true);
            }
            if (rps <= 0.0f) {
                if (in.fire && (!shotgun || (fire_cooldown_ <= 0.f && (!counted || ammo.full())))) {
                    if (counted) { ammo.shot(); if (shotgun) ammo.shot(); }
                    if (shotgun) fire_cooldown_ = .215f;
                    glm::vec3 o; const glm::vec3 d = sys<BodySys>().shot_aim(o);      // (third person: toward what the crosshair is on - tps.cpp)
                    if (shotgun) sys<CombatSys>().fire_projectile(o, sys<CombatSys>().aim_assist_bend(o, d, true), true, true);
                    else sys<CombatSys>().fire_projectile(o, sys<CombatSys>().spread_shot_dir(sys<CombatSys>().aim_assist_bend(o, d, rifle), rifle), rifle);
                }
            } else if (in.fire_held) {
                float interval = 1.0f / rps;
                // (no debt beyond one shot: at a frame rate below the fire rate the cooldown ran far below
                //  zero, and once the frame rate came back the gun fired every frame until it was paid)
                fire_cooldown_ = std::max(fire_cooldown_, -interval);
                if (fire_cooldown_ <= 0.0f) {
                    // (the direction: inside the cone of the weapon's spread, game/aim_spread.h)
                    glm::vec3 o; const glm::vec3 d = sys<BodySys>().shot_aim(o);      // (third person: toward what the crosshair is on - tps.cpp)
                    if (counted) ammo.shot();
                    sys<CombatSys>().fire_projectile(o, sys<CombatSys>().spread_shot_dir(sys<CombatSys>().aim_assist_bend(o, d, rifle), rifle), rifle);
                    fire_cooldown_ += interval;
                }
            } else {
                fire_cooldown_ = 0.0f;  // reset between bursts
            }
        }
    }

    sys<SmokeSys>().tick_airstrike(state_ == State::Playing ? frame_dt : 0.0f, airstrike_click_ && state_ == State::Playing);
    airstrike_click_ = false;
}

// The player and the physics world, in fixed steps of 1 / 120 s: movement (walking, swimming,
// flying), collisions, the rigid bodies - and once a second the statistics line of the log.
void VulkanEngine::loop_simulate(InputFrame& in, float frame_dt) {
    constexpr float kFixedDt = 1.0f / 120.0f;  // 120 Hz physics
#ifdef __APPLE__      // (slower frames there: with 6 the world ran in slow motion under 20 frames a second)
    constexpr int   kMaxTicksPerFrame = 15;
#else
    constexpr int   kMaxTicksPerFrame = 6;
#endif
    auto step_world = [&] {
        if (!physics_) return;
        { CPU_SCOPE("+physics"); physics_->step(kFixedDt); }
        if (rock_fall_) rock_fall_->tick_fall(*this, kFixedDt);
    };
    // Fixed-timestep physics: accumulate frame dt, drain in fixed ticks.
    last_physics_ticks_ = 0;
    if (state_ == State::Playing) {
        physics_accumulator_ += frame_dt;
        if (physics_accumulator_ > kFixedDt * (kMaxTicksPerFrame + 1)) {
            sim_debt_s_ += physics_accumulator_ - kFixedDt * kMaxTicksPerFrame;      // (time that will not be simulated)
            physics_accumulator_ = kFixedDt * kMaxTicksPerFrame;  // anti-spiral
        }
        while (physics_accumulator_ >= kFixedDt &&
               last_physics_ticks_ < kMaxTicksPerFrame) {
            prev_player_position_ = player_.position;
            if (physics_) for (auto* port : {env_->yachts.get()}) {
                if (!port) continue;
                const auto wind=env_->water_wind;
                auto& fleet=*port;
                const bool serving=net_ && net_->role()==net::Role::Host;
                glm::vec3 observer=player_.position;
                const auto dock=fleet.dock();
                if (serving) {
                    float nearest=fleet.distance_to(observer);
                    for (const auto& peer:net_->players()) {
                        if (!peer.fresh || nearest<110.f) continue;
                        const auto& p=peer.state;
                        const glm::vec3 position(p.px,p.py,p.pz);
                        const float d=fleet.distance_to(position);
                        if (d<nearest) { observer=position; nearest=d; }
                    }
                }
                fleet.advance(*physics_,kFixedDt,observer,globe::current().home && rt_.water_enabled,
                    [&](float x,float z) { return gannet::Surface{sys<WaterSys>().water_surface_live(x,z),sys<WaterSys>().water_flow_at(x,z)}; },
                    glm::vec2(wind)*wind.z);
                if (net_ && fleet.simulated) {
                    const double ms=net_->session_ms();
                    if (serving && ms>=fleet.next_send) {
                        net_->send_moorings(fleet.capture(*physics_,ms),dock);
                        fleet.next_send=ms+100.;
                    } else if (net_->role()==net::Role::Client && net_->moorings()) {
                        fleet.reconcile(*physics_,*net_->moorings(),ms,kFixedDt);
                    }
                }
            }
            sys<CargoShipSys>().cargo_ship_step(kFixedDt);       // (the cargo ship, before the boats that keep clear of her: levels/city/code/cargo_ship.cpp)
            sys<SpeedboatsSys>().boat_physics(kFixedDt);          // (the speedboats: vehicles/speedboat.cpp)
            player_.step_smooth_prev = player_.step_smooth_offset;      // (drawn between the ticks as the position is: compute_frame_view)
            game::PlayerInput pin{};
            pin.fwd = in.fwd; pin.back = in.back;
            pin.left = in.left; pin.right = in.right;
            pin.ax = in.move_x; pin.ay = in.move_y;     // (the stick: how far, not only which way)
            pin.jump = in.jump;
            pin.sprint = in.sprint;
            pin.crawl = in.crawl;
            pin.aiming = body_aim_;
            pin.gravity = game_.gravity;
            if (sys<StrongboxSys>().strongbox_busy() && (pin.fwd || pin.back || pin.left || pin.right || pin.jump || std::abs(pin.ax) + std::abs(pin.ay) > .4f)) sys<StrongboxSys>().strongbox_walk_away();
            sys<PartySys>().party_steer(pin, kFixedDt);
            if (sys<RestSys>().sleep_busy() || sys<RestSys>().seat_busy() || sys<StrongboxSys>().strongbox_busy()) { pin.fwd = pin.back = pin.left = pin.right = pin.jump = pin.sprint = pin.crawl = false; pin.ax = pin.ay = 0.0f; }      // (in a bed: player/sleep.cpp; on a seat: player/seat.cpp)
            if (fly_mode_ || sys<RestSys>().seat_busy() || sys<RestSys>().sleep_busy()) player_.traversal = {};
            if (player_.traversal.bracing()) {
                pin.fwd = pin.back = pin.left = pin.right = pin.sprint = false;
                pin.ax = pin.ay = 0.f;
            }
            last_pin_ = pin;                 // (what the player wants: the animation's prediction reads it)
            // Water: how much of the 1.8 m body is under the surface.
            // When the feet no longer reach he swims, and wades before that: game/swim.h.
            {
                const float wl = sys<WaterSys>().water_surface_drawn(player_.position.x, player_.position.z);     // (the sea's swell lifts and drops it, and the solver's wave - a car's wake - as drawn)
                const float feet0 = player_.position.y - 0.9f;
                // Winter: the lake is frozen - no wading or swimming, the ice carries (below).
                // (the stream runs on through the winter: the water shader draws no ice on it)
                const bool frozen = season_w_[3] > 0.6f && !(wc::stream_surface(glm::vec2(player_.position.x, player_.position.z), rt_.water_level) > rt_.water_level + 0.005f);
                const bool open_w = !frozen && !fly_mode_ && sys<WaterSys>().water_at(player_.position.x, player_.position.z);
                const float sub = open_w ? glm::clamp((wl - feet0) / 1.8f, 0.0f, 1.0f) : 0.0f;
                static game::swim::Depth depth;
                depth.afloat = player_swimming_;
                player_swimming_ = depth.update(open_w, wl - feet0, kFixedDt) || player_.swim_out.active;
                pin.swim = player_swimming_;
                pin.water_y = wl;
                pin.wade = player_swimming_ ? 0.0f : glm::smoothstep(0.08f, 0.6f, sub);
                pin.wade_pace = open_w && !player_swimming_ ? game::swim::wade_pace(wl - feet0) : 1.0f;
                pin.stair_pace = player_.on_ground && !player_swimming_ && !fly_mode_ ? sys<StairStepsSys>().pace(game::kPlayerMove.max_walk_speed *
                    game::pace_mult(pin.sprint && !pin.crawl, pin.crawl, pin.aiming) * std::min(glm::length(pin.move_axis()), 1.0f)) : 1.0f;
                // Entering the water: a splash sized by how hard we hit it.
                const float prev_feet = prev_player_position_.y - 0.9f;
                (void)prev_feet;
                if (open_w && player_water_prev_sub_ <= 0.0f && sub > 0.0f && player_.velocity.y < -2.5f)
                    sys<WaterSys>().spawn_water_splash(glm::vec3(player_.position.x, wl, player_.position.z),
                                       glm::clamp(1.2f + 0.25f * -player_.velocity.y, 1.5f, 5.0f));
                player_water_prev_sub_ = sub;
                // Moving through the surface leaves rings behind.
                const float hsp = std::sqrt(player_.velocity.x * player_.velocity.x +
                                            player_.velocity.z * player_.velocity.z);
                if (sub > 0.03f && sub < 0.97f && !player_.swim_out.active) {
                    swim_ripple_acc_ += kFixedDt * (0.6f + hsp);
                    if (swim_ripple_acc_ > 1.6f) {
                        swim_ripple_acc_ = 0.0f;
                        sys<WaterSys>().add_water_ripple(player_.position.x, player_.position.z,
                                         player_swimming_ ? 0.009f : hsp > 0.5f ? 0.022f : 0.012f);
                    }
                }
            }
            // What the boxes do not say of the way ahead (game/vault.h VaultWorld): a roof over him - looked for ten times a second -, the ground, who stands about.
            static std::vector<collision::AABB> bystanders;
            static bool roofed = false;
            {
                static int roof_age = 0;
                if (--roof_age <= 0) {
                    roof_age = 12;
                    const glm::vec3 e = player_.position;
                    roofed = physics_ && physics_->raycast_static(e + glm::vec3(0.0f, 0.95f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 6.0f).hit;
                    for (const auto* list : { &shelters_, &site_shelters_ })
                        for (const Shelter& s : *list) roofed = roofed || (e.x > s.lo.x && e.x < s.hi.x && e.z > s.lo.y && e.z < s.hi.y && e.y < s.top);
                }
                bystanders.clear();
                if (pin.sprint || pin.jump || player_.vault.active)
                    for (const MpAvatar& a : npc_bodies_) {
                        const glm::vec3 q(a.model[3]);
                        if (a.present && glm::distance(q, player_.position) < 9.0f) bystanders.push_back({ q - glm::vec3(0.3f, 0.0f, 0.3f), q + glm::vec3(0.3f, a.corpse ? 0.4f : 1.75f, 0.3f) });
                    }
                static game::VaultWorld around;
                around.roofed = [](void*) { return roofed; };
                around.ground = [](void* u, float x, float z) {
                    const VulkanEngine* e = static_cast<const VulkanEngine*>(u);
                    float g = e->sample_terrain_height(x, z);
                    if (float wh = 0.0f; road_floor_at(x, z, wh) && wh > g) g = wh;
                    return g;
                };
                around.user = this;
                around.people = bystanders;
                pin.around = &around;
                pin.furniture_step = roofed ? collision::kFurnitureStep : collision::kStepHeight;
            }
            pin.mouse_dx = 0.0f;  // mouse already applied above
            pin.mouse_dy = 0.0f;
            const glm::vec3 pre_step_position = player_.position;
            glm::vec3 pre_vel = player_.velocity;
            bool was_on_ground = player_.on_ground;
            const int pre_air_jumps = player_.air_jumps_left;
            if (fly_mode_) {
                // Free flight: along the view direction, Space up, Ctrl
                // down, Shift for a burst. No gravity, no collision.
                const float cp = std::cos(player_.pitch), sp = std::sin(player_.pitch);
                const glm::vec3 fwd(std::sin(player_.yaw) * cp, sp, -std::cos(player_.yaw) * cp);
                const glm::vec3 rgt(std::cos(player_.yaw), 0.0f, std::sin(player_.yaw));
                glm::vec3 wish(0.0f);
                if (pin.fwd)   wish += fwd;
                if (pin.back)  wish -= fwd;
                if (pin.right) wish += rgt;
                if (pin.left)  wish -= rgt;
                if (pin.jump)  wish.y += 1.0f;
                if (pin.crawl) wish.y -= 1.0f;
                // The higher above the ground, the faster: 40 m/s low down, kilometres
                // a second on the way to orbit (so the planet can be left in a minute).
                // (height above the lowest ground, not above the hill being crossed: with the ground's
                // own height in it the speed rose and fell over every ridge - the flight surged)
                const float alt_fly = player_.position.y - rt_.water_level;
                const float speed = (pin.sprint ? 120.0f : 40.0f) * glm::clamp(alt_fly / 60.0f, 1.0f, 2000.0f);   // walking is 8 m/s
                const glm::vec3 target = glm::dot(wish, wish) > 1e-6f ? glm::normalize(wish) * speed : glm::vec3(0.0f);
                player_.velocity += (target - player_.velocity) * std::min(1.0f, 8.0f * kFixedDt);
                player_.position += player_.velocity * kFixedDt;
                // The ceiling, for now: 1000 km. Above that ordinary coordinates lose
                // too much precision (camera-relative rendering is the next step for going further).
                if (player_.position.y > 1.0e6f) { player_.position.y = 1.0e6f; player_.velocity.y = std::min(player_.velocity.y, 0.0f); }
                // Never below the ground.
                const float gmin = sample_terrain_height(player_.position.x, player_.position.z) + 0.95f;
                if (player_.position.y < gmin) { player_.position.y = gmin; player_.velocity.y = std::max(player_.velocity.y, 0.0f); }
                player_.on_ground = false;
                player_.crouch_factor = 0.0f;
                step_world();
                sys<CombatSys>().update_projectiles(kFixedDt);
                sys<CombatSys>().update_particles(kFixedDt);
                sys<CombatSys>().update_decals(kFixedDt);
                physics_accumulator_ -= kFixedDt;
                ++last_physics_ticks_;
                continue;
            }
            if (sys<RestSys>().seat_busy() || (airfield_ && airfield_->regional.passenger)) {
                // On a seat (player/seat.cpp): the root is where sitting down or getting up puts it - no walking, no
                // collisions (he is in the chair's box); the rest of the world steps as ever.
                { CPU_SCOPE("tick-aabbs"); sys<PropsSys>().rebuild_tick_aabbs(); }
                if (sys<RestSys>().seat_busy()) sys<RestSys>().seat_place_player();
                else {
                    auto& r=airfield_->regional;
                    r.walk(pin.ay+float(pin.fwd)-float(pin.back),pin.ax+float(pin.right)-float(pin.left),
                           player_.yaw,kFixedDt);
                    player_.position=r.passenger_centre();
                    player_.velocity={};
                    player_.on_ground=true;
                    player_.step_smooth_offset=player_.step_smooth_prev=0;
                }
                step_world();
                sys<CombatSys>().update_projectiles(kFixedDt);
                sys<CombatSys>().update_particles(kFixedDt);
                sys<CombatSys>().update_decals(kFixedDt);
                physics_accumulator_ -= kFixedDt;
                ++last_physics_ticks_;
                continue;
            }
            { CPU_SCOPE("tick-aabbs"); sys<PropsSys>().rebuild_tick_aabbs(); }
            CPU_SCOPE("tick-rest");
            // VIBE_TEST_BROADPHASE=1: replay the tick against EVERY static
            // collider and report any difference from the near-set result.
            static const bool kCheckBroad = std::getenv("VIBE_TEST_BROADPHASE") != nullptr;
            // Who stands on a vehicle goes with it (engine/platform_carry.h; found in jeep_player_colliders, which
            // rebuild_tick_aabbs has just run): moved as it moved, before his own step.
            // VIBE_TEST_CARRY=<frame>: at that frame the player is put on top of the nearest NPC vehicle that moves
            // faster than 3 m/s (the log says which; with VIBE_LOG_CARRY=1 it then says once a second where on the
            // vehicle his feet are). The camera's hold (VIBE_TEST_HOLD) is off with it.
            if (static const char* tc = std::getenv("VIBE_TEST_CARRY"); tc) {
                static bool put = false;
                if (!put && int(frame_number_) >= std::atoi(tc)) {
                    const NpcCar* best = nullptr; float bd = 150.0f;
                    for (const NpcCar& c : npc_cars_) {
                        if (c.agent < 0 || !c.car || std::abs(c.last_speed) < 3.0f) continue;
                        const float d = glm::distance(glm::vec3(c.car->st.body[3]), player_.position);
                        if (d < bd) { bd = d; best = &c; }
                    }
                    if (best) {
                        put = true;
                        glm::vec3 top(0.0f, 0.0f, 0.0f);
                        for (const auto& b : best->car->boxes) if (b.center.y + b.half_extents.y > top.y) top = glm::vec3(b.center.x, b.center.y + b.half_extents.y, b.center.z);
                        player_.position = glm::vec3(best->car->st.body * glm::vec4(top, 1.0f)) + glm::vec3(0.0f, 0.02f - player_.shape().min.y, 0.0f);
                        player_.velocity = glm::vec3(0.0f); player_.on_ground = true;
                        player_.yaw = std::atan2(-best->car->st.body[2].x, best->car->st.body[2].z);
                        log::infof("[carry] test: the player is put on %s (agent %d, %.1f m/s) at (%.1f, %.1f, %.1f)", best->car->dir.c_str(), best->agent, double(best->last_speed), double(player_.position.x), double(player_.position.y), double(player_.position.z));
                    }
                }
            }
            if (platform::Pending& pc = platform::pending(); pc.carry.on || pc.got_off) {
                if (pc.carry.on) { player_.position += pc.carry.move; player_.yaw += pc.carry.yaw; }
                if (pc.got_on)  { player_.velocity.x -= pc.vel.x; player_.velocity.z -= pc.vel.z; }
                if (pc.got_off) { player_.velocity += pc.vel; pc.got_off = false; }
            }
            sys<TrainWalkSys>().carry(kFixedDt);      // (in a train he goes where it goes: places/train_walk.cpp)
            // The broadphase diagnostic advances ref_player too.
            auto& chute = tps_->chute;
            if (chute.active && (player_swimming_ || pin.wade > 0.f)) {
                log::infof("[chute] water entry after %.2f s",chute.age);
                chute.active = false;
            }
            if (chute.active) {
                const float turn = pin.ax + float(pin.right) - float(pin.left);
                const float drive = pin.ay + float(pin.fwd) - float(pin.back);
                const float yaw = chute.heading;
                const auto before = chute.suspension(player_.eye_position());
                chute.step(player_.velocity, wind_vel_ * .38f, turn, drive, pin.gravity, kFixedDt);
                tps_->canopy.step(chute, kFixedDt);
                const auto after = chute.suspension(player_.eye_position()+player_.velocity*kFixedDt);
                const auto hit = game::parachute::collide(chute,tps_->canopy,player_.velocity,before,after,near_static_,near_round_);
                if (hit == game::parachute::Contact::Snag)
                    log::infof("[chute] snagged after %.2f s",chute.age);
                player_.yaw += chute.heading - yaw; // mouse look orbits independently of the wing
                pin.fwd = pin.back = pin.left = pin.right = pin.jump = pin.sprint = pin.crawl = false;
                pin.ax = pin.ay = pin.gravity = 0.f;
                last_pin_ = pin;
            }
            const float start_y = player_.position.y;
            const game::step_ease::State start_ease{player_.step_smooth_offset, player_.step_smooth_vel};
            const bool started_walking = was_on_ground && !player_swimming_ && !player_.vault.active;
            game::Player ref_player = player_;
            { CPU_SCOPE("+player");
            if (!sys<TrainWalkSys>().walk(player_, pin, kFixedDt) &&
                !sys<CargoShipSys>().cargo_ship_walk(player_, pin, tick_aabbs_, kFixedDt))      // (on the cargo ship while she turns: cargo_ship.cpp)
                game::update_player(player_, pin, tick_aabbs_, kFixedDt, tick_static_count_); }
            if (ref_player.swim_out.active && !player_.swim_out.active) player_swimming_ = false;      // (up and out: he stands from this tick on)
            const float box_y = player_.position.y;
            // The current carries a swimmer downstream (the river's and the stream's: water_fx.cpp
            // water_river_flow, the CPU twin of what the water shader draws); a wader is pushed by
            // the part of the body that is in it.
            if (rt_.water_enabled && !fly_mode_ && !player_.swim_out.active && (player_swimming_ || pin.wade > 0.0f)) {
                const glm::vec2 fl = sys<WaterSys>().water_flow_at(player_.position.x, player_.position.z, 1.2f);     // (the shallow-water solver's current round the body where it runs: water_solver.cpp)
                const float k = player_swimming_ ? 0.9f : 0.35f * pin.wade;
                // (through the colliders: the current must not carry a body into a boulder or a pier)
                if (fl.x != 0.0f || fl.y != 0.0f)
                    player_.position = collision::slide_move(player_.shape(), player_.position, glm::vec3(fl.x, 0.0f, fl.y) * k,
                                                             tick_aabbs_, kFixedDt, 2, tick_static_count_).position;
            }
            // Frozen lake: the ice is a floor at the water level.
            if (season_w_[3] > 0.6f && !fly_mode_ && rt_.water_enabled &&
                player_.position.y - 0.9f < rt_.water_level + water_level_off(player_.position.x, player_.position.z) + 0.02f &&
                sys<WaterSys>().water_at(player_.position.x, player_.position.z)) {
                player_.position.y = rt_.water_level + water_level_off(player_.position.x, player_.position.z) + 0.92f;      // (the level here: the river falls, the sea lies 1 m under the datum)
                if (player_.velocity.y < 0.0f) player_.velocity.y = 0.0f;
                player_.on_ground = true;
                player_.air_jumps_left = game::Player::kAirJumps;
            }
            if (kCheckBroad) {
                static std::vector<collision::AABB> full;
                static uint64_t ticks = 0, bad = 0;
                full.assign(world_.aabbs.begin(), world_.aabbs.end());
                full.insert(full.end(), sys<PackagesSys>().pkg_colliders().begin(), sys<PackagesSys>().pkg_colliders().end());
                full.insert(full.end(), voxel_->collision_aabbs.begin(), voxel_->collision_aabbs.end());
                const size_t full_static = full.size();
                full.insert(full.end(), tick_aabbs_.begin() + static_cast<std::ptrdiff_t>(tick_static_count_), tick_aabbs_.end());
                game::update_player(ref_player, pin, full, kFixedDt, full_static);
                if (glm::distance(ref_player.position, player_.position) > 1e-4f ||
                    ref_player.on_ground != player_.on_ground) ++bad;
                if (++ticks % 300 == 0)
                    log::infof("[broadphase-check] %llu ticks, %llu mismatches, near set %zu of %zu colliders",
                               static_cast<unsigned long long>(ticks), static_cast<unsigned long long>(bad),
                               tick_static_count_, full_static);
            }

            // Terrain ground clamp. update_player collides only
            // against AABBs; the heightfield isn't an AABB so the
            // player would free-fall through it. We:
            //   1. Sample terrain at player XZ.
            //   2. Estimate slope normal from finite differences;
            //      anything steeper than ~50° is a "wall" — no
            //      ground-clamp, the player slides off.
            //   3. If feet sank below ground, snap up.
            //   4. STICKY GROUNDING: if the player WAS grounded
            //      last tick and is still moving downward (or zero)
            //      vertically and their feet sit within kStepDown
            //      above the new ground sample, snap them DOWN.
            //      Without this, walking down a slope alternates
            //      airborne/grounded each frame — gravity accumulates
            //      between snaps and the player slides faster than
            //      they intended (the user's "weird sliding").
            {
                constexpr float kHalfHeight   = 0.9f;
                constexpr float kStepDown     = 0.45f;
                constexpr float kMinGroundN   = 0.55f;  // ≈56° max walkable
                constexpr float kSampleDelta  = 1.0f;
                float gx = player_.position.x;
                float gz = player_.position.z;
                sys<TunnelsSys>().keep_in(player_.position, player_.velocity); gx = player_.position.x; gz = player_.position.z;      // (not out through a tunnel's wall)
                // The stone bridge's deck is a floor like the terrain (it has no collision
                // boxes: tiled boxes on a sloping, diagonal deck are a field of lips) - for a
                // player who is on or above it, not for one walking underneath.
                const float feet_now = player_.position.y - kHalfHeight;
                bool deck_hit = false;
                auto ground_at = [&](float x, float z) {
                    float g = sample_terrain_height(x, z);
                    deck_hit = false;
                    if (bridge_placed_) {
                        const float dk = game::stone_bridge_deck_height(bridge_a_, bridge_b_, 2.0f * castle_road_.half_width, x, z);
                        if (dk > g && feet_now > dk - 0.7f) { g = dk; deck_hit = true; }
                    }
                    // (a sloping paved pad - a ramp to a road, a drive's end: a level one is a collider box -
                    //  is a floor the same way: internal.h sloped_pad_top, 2026-12-01)
                    if (const float sp = sloped_pad_top(drive_pads_, x, z); sp > g && feet_now > sp - 0.7f) g = sp;
                    // (a road's pavement: the kerb and the footway as drawn - engine/road_walk.h Floor, 2026-12-11)
                    if (float wh = 0.0f; road_floor_at(x, z, wh) && wh > g && feet_now > wh - 0.7f) g = wh;
                    return g;
                };
                float h0  = ground_at(gx, gz);
                const bool on_deck = deck_hit;
                // (on the deck the floor is level for the slope test: a sample a metre to the
                // side may lie beyond the parapet, 17 m down - that is not a slope)
                float hpx = on_deck ? h0 : ground_at(gx + kSampleDelta, gz);
                float hnx = on_deck ? h0 : ground_at(gx - kSampleDelta, gz);
                float hpz = on_deck ? h0 : ground_at(gx, gz + kSampleDelta);
                float hnz = on_deck ? h0 : ground_at(gx, gz - kSampleDelta);
                glm::vec3 n(-(hpx - hnx) / (2.0f * kSampleDelta),
                             1.0f,
                             -(hpz - hnz) / (2.0f * kSampleDelta));
                n = glm::normalize(n);
                bool walkable = n.y > kMinGroundN;
                // Support the sole on the uphill side of the capsule. The centre
                // height alone buries the leading foot on steep grades.
                if (!on_deck && n.y < 0.94f && !player_swimming_ && !fly_mode_ && !player_.vault.active) {
                    const glm::vec2 uphill = -glm::normalize(glm::vec2(n.x, n.z));
                    const float toe = sample_terrain_height(gx + 0.23f * uphill.x, gz + 0.23f * uphill.y);
                    h0 += std::clamp(toe - h0, 0.0f, 0.28f) * std::clamp((0.94f - n.y) / 0.15f, 0.0f, 1.0f);
                }

                float feet = player_.position.y - kHalfHeight;
                if (feet < h0) {
                    // Snapped up onto terrain.
                    player_.position.y = h0 + kHalfHeight;
                    if (player_.velocity.y < 0.0f) player_.velocity.y = 0.0f;
                    if (walkable) player_.on_ground = true;
                } else if (walkable && was_on_ground && !player_swimming_ &&
                           !player_.on_ground &&
                           player_.velocity.y <= 0.5f &&
                           (feet - h0) < kStepDown) {
                    // Sticky-ground: pull the player down onto the
                    // surface they were just on. Keeps slopes and
                    // stairs feeling "stuck to the ground" instead of
                    // hopping on every step.
                    //
                    // Skip if slide_move already grounded us on a brush
                    // (player_.on_ground TRUE this tick). Otherwise the
                    // castle floor brush sits 5 cm above the heightmap
                    // plateau and sticky-ground yanks the player DOWN
                    // through the floor every tick — depenetration
                    // pushes them back up next frame, oscillating
                    // between 22.0 and 22.05. That oscillation:
                    //   - reads as "invisible terrain" (heightmap
                    //     under the rendered castle floor),
                    //   - disrupts stair step-up (player feet keep
                    //     reverting to terrain Y between steps).
                    player_.position.y = h0 + kHalfHeight;
                    player_.velocity.y = 0.0f;
                    player_.on_ground = true;
                } else if (!player_.on_ground && !player_swimming_ && !fly_mode_ && !player_.vault.active &&
                           game::follows_slope(pre_step_position, player_.position, kHalfHeight, h0, n,
                                               player_.velocity.y, ground_at)) {
                    player_.position.y = h0 + kHalfHeight;
                    player_.velocity.y = 0.f;
                    player_.on_ground = walkable;
                }
            }
            // Off a floor's edge onto the ground beside it, or up onto it (a terrace, a kerb's back, a step of a house): more in one tick than any
            // slope gives, so a step - eased as the boxes' steps are. (Only beside rocks was it eased before 2026-12-26: elsewhere the
            // whole picture dropped 0.4 m in a frame. The rocks' own rule below works the same tick out again from the start.)
            if (!fly_mode_ && started_walking && player_.on_ground && !player_.vault.active && std::abs(player_.position.y - box_y) > 0.08f) {
                const auto ease = game::step_ease::resolved_step(start_ease, player_.position.y - start_y, kFixedDt);
                player_.step_smooth_offset = ease.off;
                player_.step_smooth_vel = ease.vel;
            }
            // Rock formations: their own surface (game/tri_collision.h), not boxes. The body is a
            // capsule pushed out of the rock's triangles: a face one can stand on is ground (lifted
            // straight onto it), a steep face is a wall that is slid down, an overhang a ceiling.
            // Walking down the rock the walker is kept on it as on the terrain (the sticky snap).
            //
            // (2026-11-27, "moving against a small thing the movement stops; the mesh rocks are
            // sharp and difficult to move around") The wall test now starts at the STEP height:
            // the capsule's lower sphere sits kStepUp over the feet, so an edge, a knob or a lip
            // below that is not a wall but a step - the floor probe (centre and an eight-point ring) finds the highest walkable face within the step and lifts the walker
            // onto it, eased on the screen by step_smooth_offset. Before, the whole body was the
            // capsule and any edge over 13 cm (where the push turns steeper than the walkable
            // slope) stopped it. The same for the round obstacles (boulders, trunks, the water's
            // boulders: AABB::round, tri_collision.h round_in_box) - the walker glides round them
            // instead of catching on the corners of their boxes. VIBE_WALK_OLD=1: as before;
            // VIBE_WALK_STEP=<m>: the step (0.48; 0.40 before 2026-12-24).
            static const bool kWalkOld = std::getenv("VIBE_WALK_OLD") != nullptr;
            static const float kStepUp = [] { const char* e = std::getenv("VIBE_WALK_STEP"); return e ? std::clamp(float(std::atof(e)), 0.05f, 0.6f) : game::rock_walk::kStepUp; }();
            static std::vector<tricol::Round> rounds;
            rounds.clear();
            if (!fly_mode_ && !kWalkOld)
                for (const collision::AABB& o : tick_rounds_)
                    if (std::abs(0.5f * (o.min.x + o.max.x) - player_.position.x) < 4.0f + 0.5f * (o.max.x - o.min.x) &&
                        std::abs(0.5f * (o.min.z + o.max.z) - player_.position.z) < 4.0f + 0.5f * (o.max.z - o.min.z))
                        rounds.push_back(tricol::round_in_box(o.min, o.max));
            if (!fly_mode_ && !kWalkOld) {
                const std::vector<const tricol::Mesh*>& rocks = sys<RocksSys>().rockf_walk_meshes();
                if (!rocks.empty() || !rounds.empty()) {
                    // (the step itself: game/rock_walk.h; uphill the slope's own rise goes on top of it)
                    const float rise = was_on_ground ? game::rock_walk::uphill(player_, pre_step_position, [&](float x, float z) { return sample_terrain_height(x, z); }) : 0.0f;
                    const auto stood = game::rock_walk::step(player_, rocks, rounds, was_on_ground, player_swimming_, kStepUp + rise);
                    const tricol::Contact& c = stood.contact; const bool ground = stood.ground;
                    // A rock on top of terrain or a box can win back the same
                    // height every tick. Ease only the final signed step, including
                    // the descent back to terrain. Leave jumps and landings alone.
                    if (started_walking && player_.on_ground && !player_.vault.active &&
                        (ground || std::abs(player_.position.y - box_y) > .02f)) {
                        const auto ease = game::step_ease::resolved_step(start_ease, player_.position.y - start_y, kFixedDt);
                        player_.step_smooth_offset = ease.off;
                        player_.step_smooth_vel = ease.vel;
                    }
                    static const bool kLogWalk = std::getenv("VIBE_LOG_WALK") != nullptr;
                    static int walk_log_n = 0;
                    if (kLogWalk && c.touched && (++walk_log_n % 30) == 1)
                        log::infof("[walk] touched rock/round at (%.2f, %.2f, %.2f): push (%.2f, %.2f, %.2f), ground %d, speed %.2f, %zu rounds near",
                                   player_.position.x, player_.position.y, player_.position.z, c.push.x, c.push.y, c.push.z, int(ground),
                                   glm::length(glm::vec2(player_.velocity.x, player_.velocity.z)), rounds.size());
                }
            }
            if (!fly_mode_ && kWalkOld) {
                const std::vector<const tricol::Mesh*>& rocks = sys<RocksSys>().rockf_walk_meshes();
                if (!rocks.empty()) {
                    constexpr float kR = 0.3f, kWalkN = 0.55f, kStepDown = 0.45f;
                    const float half = game::Player::kHalfExtents.y;
                    glm::vec3 a = player_.position - glm::vec3(0.0f, half - kR, 0.0f);
                    glm::vec3 b = player_.position + glm::vec3(0.0f, half - kR, 0.0f);
                    const tricol::Contact c = tricol::resolve_capsule(rocks, a, b, kR, player_.velocity, kWalkN);
                    if (c.touched) player_.position = 0.5f * (a + b);
                    bool ground = c.ground;
                    if (!ground && player_.velocity.y <= 0.5f) {
                        // resting on the rock (no push this tick), or walking down it
                        const float feet = player_.position.y - half;
                        const float reach = (was_on_ground && !player_swimming_) ? kStepDown : 0.06f;
                        float fy = 0.0f; glm::vec3 fn(0.0f, 1.0f, 0.0f);
                        if (tricol::floor_below(rocks, player_.position.x, player_.position.z, feet + 0.05f, feet - reach, kWalkN, fy, fn)) {
                            player_.position.y = fy + half;
                            if (player_.velocity.y < 0.0f) player_.velocity.y = 0.0f;
                            ground = true;
                        }
                    }
                    if (ground) { player_.on_ground = true; player_.air_jumps_left = game::Player::kAirJumps; }
                }
            }
            if (fly_mode_ || sys<RestSys>().seat_busy() || player_swimming_ || player_.vault.active || ref_player.vault.active || sys<RestSys>().sleep_busy()) {
                player_.traversal = {};
            } else {
                const auto d = player_.position - pre_step_position;
                player_.traversal.finish(player_.on_ground, player_.position.y - start_y,
                                         glm::length(glm::vec2(d.x, d.z)), pre_vel.y, kFixedDt);
            }
            if (chute.active && player_.on_ground) {
                log::infof("[chute] landed after %.2f s, vertical speed %.1f m/s", chute.age, pre_vel.y);
                chute.active = false;
            }
            // Audio triggers from the player tick. Land sound used to
            // fire on every air→ground transition, but on_ground flickers
            // each tick while walking over uneven terrain → it doubled as
            // an unwanted footstep sound. Removed; only jump remains.
            if (audio_ && state_ == State::Playing) {
                if (was_on_ground && !player_.on_ground && pin.jump && !player_swimming_) {
                    audio_->play_local(ClipID::Jump, 0.7f, 0.06f, 0.10f);
                }
                // The second jump, in the air: it had no sound at all.
                if (player_.air_jumps_left < pre_air_jumps && !player_.on_ground && !player_swimming_)
                    audio_->play_local(ClipID::Jump, 0.5f, 0.06f, 0.10f);
                // Landing: only after a real fall (5 m/s down or more). The plain "touched the
                // ground" test flickers while walking over bumps - that is why it was removed.
                if (!was_on_ground && player_.on_ground && pre_vel.y < -5.0f && !player_swimming_)
                    audio_->play_local(ClipID::Land, glm::clamp(-pre_vel.y / 15.0f, 0.3f, 1.0f), 0.06f, 0.08f);
            }
            // Player only. Scripted scenes have their own sound mix. (without sound the steps still throw up snow)
            if (const bool heard = audio_ && audio_->ok(); heard || env_->snow > 0.3f) {
                static const bool muted = std::getenv("VIBE_NO_STEPS") != nullptr;
                static footsteps::Cadence cadence;
                const float speed = glm::length(glm::vec2(player_.velocity.x,player_.velocity.z));
                const bool moving = !muted && state_ == State::Playing && !sys<StorySys>().story_active() &&
                    player_.traversal.slide<=0 && !player_.traversal.bracing() && player_.on_ground &&
                    !player_swimming_ && !fly_mode_ && !body_seated_ && speed>.8f && speed<14;
                const int variant = cadence.advance(speed,kFixedDt,moving);
                if (variant>=0) {
                    const float x=player_.position.x, z=player_.position.z;
                    const float feet=player_.position.y-game::Player::kHalfExtents.y;
                    const float h=sector_roads::near_tubes().ground(x,z,world_ground_height(x,z,rt_.water_level,9));
                    const bool paved=highway::distance(x,z)<5.7f || sector_road_paved(x,z,feet);
                    float ny=1;
                    if (!paved && feet<=h+.25f && h>rt_.water_level+1.8f && season_w_[3]<=.5f) {
                        const float dx=world_ground_height(x+1,z,rt_.water_level,9)-h;
                        const float dz=world_ground_height(x,z+1,rt_.water_level,9)-h;
                        ny=1/std::sqrt(1+dx*dx+dz*dz);
                    }
                    const auto surface=footsteps::surface(paved,feet-h,h-rt_.water_level,ny,season_w_[3]);
                    const float vol=glm::clamp(.132f+.022f*speed,.15f,.39f)*(1-.55f*player_.crouch_factor);
                    // POWDER: the boot throws a little loose snow forwards and up, more of it at a run (snow_surface.glsl is the snow it lies in)
                    if (surface==footsteps::Snow && gpup::on() && env_->ws.melt<.15f) {
                        const float run=glm::smoothstep(1.2f,6.0f,speed);
                        const glm::vec3 way=glm::vec3(player_.velocity.x,0,player_.velocity.z)/std::max(speed,.1f);
                        gpup::Burst b; b.kind=gpup::Dust; b.count=uint32_t(3+int(9*run));
                        b.pos=glm::vec3(x,feet+.05f,z)-way*.10f; b.pos_jit=glm::vec3(.09f,.03f,.09f);
                        b.vel=way*(.35f*speed)+glm::vec3(0,.35f+.75f*run,0); b.vel_jit=.25f+.45f*run;
                        b.size=.03f+.03f*run; b.size_jit=.5f; b.life=.55f+.5f*run; b.life_jit=.4f;
                        // (over 1: a puff is lit at about half of what the snow under it gets, and at .9 it was a dark smudge on it)
                        b.color=glm::vec3(1.62f,1.70f,1.80f); b.opacity=.30f+.25f*run; b.floor_y=feet-.03f;
                        gpup::emit(b);
                    }
                    const float wet = 1.0f - pin.wade_pace;      // (through water: the ground under it is dull, the leg splashes)
                    if (heard) audio_->play_local(ClipID(int(ClipID::StepFirst)+surface*footsteps::variants+variant),vol*(1.0f-0.9f*std::min(wet*4.0f,1.0f)),.045f,.085f);
                    if (heard && wet > 0.02f) world_sound_->play_effect(ClipID::Splash,glm::vec3(x,feet+0.1f,z),glm::clamp(.05f+.30f*wet,.05f,.20f)*glm::clamp(speed*.5f,.3f,1.0f),1.05f+.08f*float(variant),0.0f,3200.0f);
                    if (static const bool lg=std::getenv("VIBE_LOG_STEPS")!=nullptr; lg)
                        log::infof("[steps] %s %d at %.1f m/s",footsteps::names[surface],variant+1,double(speed));
                }
            }
            { CPU_SCOPE("+pushes"); sys<CombatSys>().apply_player_pushes(pre_vel); }
            step_world();
            { CPU_SCOPE("+projectiles"); sys<CombatSys>().update_projectiles(kFixedDt); }
            { CPU_SCOPE("+particles"); sys<CombatSys>().update_particles(kFixedDt); }
            { CPU_SCOPE("+decals"); sys<CombatSys>().update_decals(kFixedDt); }
            physics_accumulator_ -= kFixedDt;
            ++last_physics_ticks_;
        }

        // Continuous spawner: drop a new tilted box on a timer derived
        // from the user-configurable cubes-per-minute setting.
        float interval = 60.0f / std::max(1.0f, float(game_.cubes_per_minute));
        spawn_timer_ += frame_dt;
        // (2026-11-25: nothing falls on the castle any more - the user asked for it to stop.
        //  VIBE_BOX_RAIN=1 brings it back.)
        static const bool box_rain = std::getenv("VIBE_BOX_RAIN") != nullptr;
        while (spawn_timer_ >= interval) {
            spawn_timer_ -= interval;
            if (box_rain) sys<PropsSys>().spawn_random_box();
        }

        pos_log_timer_ += frame_dt;
        if (pos_log_timer_ >= 1.0f) {
            pos_log_timer_ = 0.0f;
            glm::vec2 hv(player_.velocity.x, player_.velocity.z);
            log::infof("player pos=(%.3f, %.3f, %.3f) vel=(%.3f, %.3f, %.3f) "
                       "speed_h=%.3f grounded=%d feet_y=%.3f fps=%.1f ticks=%d",
                       player_.position.x, player_.position.y, player_.position.z,
                       player_.velocity.x, player_.velocity.y, player_.velocity.z,
                       glm::length(hv),
                       player_.on_ground ? 1 : 0,
                       player_.position.y - game::Player::kHalfExtents.y,
                       ema_fps_, last_physics_ticks_);
            log::infof("state  proj=%zu particles=%zu dyn_props=%zu "
                       "tlas_n=%u frame=%llu vk_warn=%llu vk_err=%llu",
                       projectiles_.size(), particles_.size(),
                       dyn_props_.size(), last_tlas_n_,
                       static_cast<unsigned long long>(frame_number_),
                       static_cast<unsigned long long>(g_validation_warning_count.load()),
                       static_cast<unsigned long long>(g_validation_error_count.load()));
            if (gpu_query_pool_) {
                log::infof("gpu    frame=%.2f ms (TDR limit ~2000 ms)",
                           gpu_timers_.scene_ms);
                prof_log();
            }
        }
    }
}

// Per-frame upkeep between the simulation and the frame: jobs that finished in the
// background (replanting, baking), rebuilds a changed setting asked for, the environment
// (time of day, weather), the listener's position for the sound.
void VulkanEngine::loop_upkeep(InputFrame& in, float frame_dt) {
    // Voxel destruction: debounced heavy work (collapse + collision
    // rebuild) once per frame, off the per-bullet impact path.
    { CPU_SCOPE("+uk-voxel"); sys<VoxelSys>().process_voxel_updates(frame_dt); }
    sys<CombatSys>().tick_flashlight(frame_dt);       // F key, sway, beam direction
    // Test hooks: VIBE_TEST_ZONE=<zone> paints a 70 m disc of that zone
    // 90 m ahead of the camera on frame 5; VIBE_TEST_EDIT=1 opens edit
    // mode with the zone tool (for UI captures).
    {
        static const char* kTestZone = std::getenv("VIBE_TEST_ZONE");
        static const bool kTestEdit = std::getenv("VIBE_TEST_EDIT") != nullptr;
        if (frame_number_ == 5 && (kTestZone || kTestEdit)) {
            const glm::vec3 fw(std::sin(player_.yaw), 0.0f, -std::cos(player_.yaw));
            terrain_brush_world_pos_ = player_.position + fw * 90.0f;
            terrain_brush_world_pos_.y = sample_terrain_height(terrain_brush_world_pos_.x, terrain_brush_world_pos_.z);
            terrain_brush_has_hit_ = true;
            if (kTestZone) {
                const float keep = terrain_brush_radius_;
                terrain_brush_radius_ = 70.0f;
                paint_active_ = std::clamp(std::atoi(kTestZone), 1, int(paint_.presets.size()) - 1);
                sys<PlantsSys>().paint_veg(false);
                terrain_brush_radius_ = keep;
                sys<PlantsSys>().request_paint_apply(false);
            }
            if (kTestEdit) { terrain_edit_mode_ = true; terrain_brush_mode_ = TerrainBrushMode::ZonePaint; }
        }
    }
    if (veg_replant_request_ && !veg_job_active_) {
        veg_replant_request_ = false;
        sys<PlantsSys>().start_veg_replant();                 // placement runs in the background
    }
    // (each named in the hitch log: streaming that stalls a frame showed as "unaccounted")
    { CPU_SCOPE("regions"); sys<TerrainDataSys>().regions_update(); }                        // (regions.cpp: the height tiles round the camera; before what reads the ground)
    { CPU_SCOPE("wv-nf"); sys<PlantsSys>().wv_nf_poll(); }
    { CPU_SCOPE("mirror"); sys<WaterSys>().mirror_land_poll(); }                     // (the land the water mirrors: water_mirror.cpp)
    { CPU_SCOPE("hw"); sys<RoadFurnitureSys>().hw_poll(); }
    { CPU_SCOPE("hw-objects"); sys<RoadFurnitureSys>().hw_objects_poll(); }
    { CPU_SCOPE("rockf"); sys<RocksSys>().rockf_poll(); }                            // (rock formations near the player: rock_formations_gpu.cpp)
    { CPU_SCOPE("objects"); sys<PropsSys>().objects_poll(); }                        // (object fields: cells in and out round the eye - objects.cpp)
    { CPU_SCOPE("shop"); sys<PropsSys>().shop_poll(); }                             // (the mart's goods near the station: shop_goods.cpp)
    sys<SpottingSys>().spot_tick();                                                    // (the spotters' caravan: VIBE_TEST_SPOT_BUY - spotting.cpp)
    { CPU_SCOPE("airfield"); sys<AirfieldSys>().airfield_poll(); }                         // (the airfield's model streamed in near it: airfield.cpp)
    { CPU_SCOPE("sectors"); sys<SectorsSys>().tick(state_ == State::Playing ? frame_dt : 0.0f); }      // (which sectors stand round the player, what happens in them: places/sectors.cpp, sector_events.cpp)
    sys<TrainWalkSys>().after(frame_dt);
    { CPU_SCOPE("far-sectors"); sys<FarSectorsSys>().tick(); }      // (the places seen from far away: places/far_sectors.cpp)
    { CPU_SCOPE("place packages"); sys<PackagesSys>().pkg_stream_poll(); }                  // (the streamed place packages: their files by distance, what is drawn of each - package_stream.cpp)
    { CPU_SCOPE("place sounds"); sys<PlaceSoundsSys>().tick(frame_dt); }                  // (the loops a place brings with it, near the player: places/place_sounds.cpp)
    { CPU_SCOPE("power"); sys<PowerStationSys>().power_poll(); }                             // (the power station streamed in near it, the lines' nearest wires: power_station.cpp, power_lines.cpp)
    { CPU_SCOPE("doors"); sys<DoorsSys>().wdoor_tick(frame_dt); }                      // (every door of the world: doors.cpp)
    { CPU_SCOPE("metal box"); sys<StrongboxSys>().strongbox_tick(frame_dt); }              // (the old cabin's metal box: levels/city/code/strongbox.cpp)
    sys<BusBoardsSys>().tick(frame_dt);      // (the bus station's boards: levels/city/code/bus_boards.cpp)
    { CPU_SCOPE("tower"); sys<TowerSys>().tower_tick(frame_dt); }                      // (the tower's lifts, the apartment as home: levels/city/code/tower.cpp)
    { CPU_SCOPE("sleep"); sys<RestSys>().sleep_tick(frame_dt); }                      // (a bed: lying down, the night, getting up - player/sleep.cpp)
    { CPU_SCOPE("station-detail"); sys<PowerStationSys>().stdet_poll(); }                    // (the service station's fine detail by zone, its jukebox and radio: station_detail.cpp)
    { CPU_SCOPE("+uk-river"); river_stream::poll(allocator_, player_.eye_position(), globe::current().home, rt_.water_level, std::clamp(rt_.terrain_raymarch_octaves, 4, 24)); }   // (the river's plants beyond the home tile)
    if (veg_job_active_ && veg_job_.valid() &&
        veg_job_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        VegJobResult r = veg_job_.get();
        veg_job_active_ = false;
        sys<PlantsSys>().finish_veg_replant(std::move(r));
        // Ground cover depends on where the tree crowns are - but that
        // rebuild stalls the game for most of a second, so while editing
        // it waits until edit mode is left.
        if (terrain_edit_mode_) scatter_after_edit_ = true;
        else scatter_rebuild_request_ = true;
    }
    if (scatter_after_edit_ && !terrain_edit_mode_) {
        scatter_after_edit_ = false;
        scatter_rebuild_request_ = true;
    }
    if (scatter_rebuild_request_) {
        scatter_rebuild_request_ = false;
        sys<PlantsSys>().rebuild_scatter();
    }

    // Castle gate animation — proximity trigger + lerp toward target
    // angles. Runs once per frame (the lerp is dt-relative so it's
    // not tied to the physics fixed-step).
    { CPU_SCOPE("+uk-doors"); sys<PropsSys>().update_doors(frame_dt); }

    // Recompute the sun shadow-map light view-proj before update_scene_ubo
    // so the matrix copied into the UBO this frame matches the geometry
    // we'll draw into the shadow target.
    // The sun's shadow map and the small plants' are redrawn in turn, one a frame (each
    // keeps the light matrix it was drawn with until its next turn).
    { CPU_SCOPE("+uk-sun-vp"); if ((frame_number_ & 1) == 0) update_sun_shadow_light_vp(); }
    // If the user changed the shadow-map resolution slider, recreate the
    // image at the new size. Cheap (one vkDeviceWaitIdle + a 4-16MB
    // alloc); only fires when the slider actually moves.
    if (rt_.shadow_map_resolution != sun_->shadow_dim) {
        vkDeviceWaitIdle(device_);
        destroy_sun_shadow_resources();
        init_sun_shadow_resources();
    }
    // (The chunk-LOD stride rebake + near-densify systems are gone —
    // the quadtree CLOD terrain has no per-chunk geometry to rebake.
    // Density follows the camera continuously via per-frame node
    // selection in update_terrain_clod_instances.)
    // Heightmap-bake supersample changed → recreate texture and
    // restart the worker so subsequent jobs run at the new ss.
    // The user can flip 1x/2x/4x freely; texture realloc is cheap.
    if (rt_.terrain_bake_supersample != terrain_shadow_active_ss_ || (terrain_shadow_stand_in_ && needs_heightmap_shadow())) {
        vkDeviceWaitIdle(device_);
        stop_terrain_shadow_worker();
        destroy_terrain_shadow_texture();
        rebuild_terrain_shadow_texture();
        start_terrain_shadow_worker();
        // Trigger an immediate re-bake at the new ss so the worker
        // refines beyond the SS=1 fallback the sync-bake replicated.
        float p_rad = glm::radians(rt_.sun_pitch_deg);
        float y_rad = glm::radians(rt_.sun_yaw_deg);
        glm::vec3 cur(std::sin(y_rad) * std::cos(p_rad),
                      std::sin(p_rad),
                      std::cos(y_rad) * std::cos(p_rad));
        enqueue_terrain_shadow_rebake(cur);
    }
    // update_scene_ubo() moved into draw(), after the prev-frame fence
    // wait: writing it here raced the GPU still reading it for the
    // previous frame (single host-visible UBO shared by both slots).
    // Heightmap sun-shadow is sun-direction-dependent. Instead of
    // re-baking the whole 1024² texture in one go (~100 ms hitch),
    // we tile the bake (kShadowTileSize per side), sort tiles by
    // distance to the camera, and drain a small budget per frame.
    // Near-camera tiles update first so grass shadows under the
    // player respond promptly to the sun slider; distant tiles
    // catch up over the next handful of frames. Threshold ~1.4°
    // — enough to absorb continuous slider drag without thrashing
    // the queue.
    // Lazy-build for the rasterised mesh/chunks/grass — only fires
    // the first time the user toggles a raymarch flag off (init
    // skips the build when raymarch is on to save VRAM).
    if (!rt_.terrain_raymarch_enabled) sys<TerrainDataSys>().ensure_terrain_raster_built();
    if (rt_.grass_enabled && !rt_.grass_raymarch_enabled) {
        sys<TerrainDataSys>().ensure_grass_raster_built();
    }
    // Prepare output views before choosing the source for this entire frame.
    { CPU_SCOPE("+uk-upscale"); rewrite_compose_image_bindings(true); }
    { CPU_SCOPE("+uk-dlss"); ensure_rr_bindings(); }
    { CPU_SCOPE("+uk-cloud"); ensure_cloud_target(); }
    // Day / night clock + weather drive the sun, sky, clouds, fog and wind.
    { CPU_SCOPE("env"); apply_environment(state_ == State::Playing ? frame_dt : 0.0f); }
    sys<StorySys>().story_env();                       // (levels/city/code/story.cpp: a story scene's sun, clouds and haze over the clock's and the weather's)
    { CPU_SCOPE("+uk-horizon"); tick_sun_horizon(); }      // far-mountain sun shadow follows the light

    // Heightmap-shadow texture is sampled by cube.frag's mesh-terrain
    // branch and grass.vert (raster grass). When raymarch terrain is on
    // AND raster grass is off, nothing reads it — skip the rebake.
    if (!terrain_data_.heights.empty() && needs_heightmap_shadow()) {
        float p_rad = glm::radians(rt_.sun_pitch_deg);
        float y_rad = glm::radians(rt_.sun_yaw_deg);
        glm::vec3 cur_sun(std::sin(y_rad) * std::cos(p_rad),
                          std::sin(p_rad),
                          std::cos(y_rad) * std::cos(p_rad));
        if (glm::distance(cur_sun, terrain_shadow_target_sun_dir_) > 0.025f) {
            enqueue_terrain_shadow_rebake(cur_sun);
        }
        { CPU_SCOPE("+uk-terrain-shadow"); tick_terrain_shadow_progressive(); }
    }
    // Menu: 'Recalculate shadows' - force a full re-bake of everything
    // precomputed: the heightmap sun-shadow texture (mesh terrain, grass,
    // deferred terrain), the curvature / sky-visibility aux map, and the
    // terrain BLAS + collision.
    if (shadow_rebake_request_ && !terrain_data_.heights.empty()) {
        shadow_rebake_request_ = false;
        const float p_rad = glm::radians(rt_.sun_pitch_deg), y_rad = glm::radians(rt_.sun_yaw_deg);
        const glm::vec3 cur_sun(std::sin(y_rad) * std::cos(p_rad), std::sin(p_rad),
                                std::cos(y_rad) * std::cos(p_rad));
        vkDeviceWaitIdle(device_);
        sys<TerrainDataSys>().destroy_terrain_aux_texture();
        sys<TerrainDataSys>().init_terrain_aux_texture();
        sys<TerrainDataSys>().refresh_terrain_blas();
        sys<TerrainDataSys>().refresh_terrain_collision();
        enqueue_terrain_shadow_rebake(cur_sun);
        log::info("[shadow] full re-bake requested from the menu");
    }
    // Re-upload the heightmap delta texture if the user sculpted /

    // added plateau noise this frame. Cheap one-shot upload of
    // dim*dim*4 bytes; happens only on the frame the dirty bit
    // is set, not every frame the brush is held.
    if (terrain_height_dirty_) {
        sys<TerrainDataSys>().terrain_bake_invalidate();          // (the baked ground texture shows the ground as it was)
        sys<TerrainDataSys>().refresh_terrain_height_texture();
        sys<TerrainDataSys>().refresh_terrain_height_full_texture();
    }
    // Reupload grass eligibility mask if a GrassAdd/GrassRemove
    // stroke modified the CPU mirror this frame. Same one-shot
    // upload pattern as the heightmap delta texture above.
    if (grass_mask_dirty_) {
        sys<TerrainDataSys>().reupload_grass_mask();
    }
    // Audio listener follows the camera. Reaping drained one-shots
    // also runs here so the active-voice list stays small.
    if (audio_) {
        { CPU_SCOPE("+uk-listener"); world_sound_->set_listener(player_.eye_position(), player_.forward()); }
        world_sound_->player_health(mp_ ? mp_->health : 0.f);
        { CPU_SCOPE("+uk-car-audio"); sys<CarSoundSys>().car_audio_tick(last_frame_dt_); }
    }
    sys<CarSoundSys>().car_horn_tick(last_frame_dt_);         // (the horns: vehicles/car_horn.cpp)
    sys<CarLampsSys>().car_lamps_tick(last_frame_dt_);        // (every car's lamp sections: car_lamps.cpp)
}

} // namespace vibe
