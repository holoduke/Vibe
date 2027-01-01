#pragma once
// Gunfire's look, the engine's side (gun_fx.cpp; the rules and numbers: engine/gun_fx.h; docs/ARCHITECTURE.md
// "Gunfire's look (2026-12-13)"). Free functions over one file-local state: no VulkanEngine member, no rebuild of
// the engine's header when it changes. All of it is local cosmetics: every machine makes it from the shots it sees.
#include "engine/gun_fx.h"
#include "game/inventory.h"
#include <glm/glm.hpp>
#include <functional>

namespace vibe {

// VIBE_GUNFX_OLD=1: off - the old cube flash, the one muzzle light at the eye, no casings / star / impact puffs.
bool gunfx_on();
// The next fire_projectile is an armed NPC's (people/wanted_world.cpp sets it just before the call): its gun and a
// key for its tracer cadence. Taken (and cleared) by gunfx_take_next.
void gunfx_next_shooter(gunfx::Gun g, uint32_t key);
void gunfx_take_next(bool rifle, gunfx::Gun& g, uint32_t& key);
// This round's tracer strength (1 full, less for the rounds between tracers - Style::tracer_every / tracer_dim).
float gunfx_tracer(gunfx::Gun g, uint32_t key);
// A shot: the flash at the muzzle (world; `view` the camera's view matrix when `view_space` - the player's own in
// first person, kept in the view's frame so it follows the gun), its light, the casing and the muzzle's smoke.
void gunfx_shot(glm::vec3 muzzle, glm::vec3 dir, gunfx::Gun g, bool view_space, const glm::mat4& view,
                glm::vec3 shooter_vel, float floor_y);
// A round stopping on something hard: a short flash, chips and a puff of dust (stone), splinters (wood).
// `mat`: impact_sparks::Mat as int. Earth, water, glass, people and cars have their own effects.
// `incoming`: the round's way; a grazing strike (under 15 degrees) on stone or metal ricochets - a short faint streak
// off the surface at a low angle (returns true: its whine is the caller's).
bool gunfx_impact(glm::vec3 pos, glm::vec3 n, glm::vec3 incoming, int mat, float floor_y);
// A thin thread of smoke, powder or dust blown out along `dir`, torn and gone in `life` s: `dense` 0..1, `scale` 1 = a muzzle's (0.8 m long).
void gunfx_wisp(glm::vec3 pos, glm::vec3 dir, float dense, float scale, float life);
// Once a frame: ages the flashes; `eye` for the distance rules.
void gunfx_tick(float dt, glm::vec3 eye);
// Before the frame's light list is filled (descriptors.cpp): the muzzle lights.
void gunfx_lights(const glm::mat4& inv_view);
// The FX pass (fx.cpp): the flashes as billboards (centre, radius, HDR tint) and strips (3 points, half widths,
// alphas, tint) of the existing flash / glow kinds. `min_w(p, w, px)`: no thinner than px render pixels. `flame(p, w, left, seed, burst)`:
// burning gas from p[0] to p[1], w its half width, or a burst round p[0] (fx_ribbon.frag kind 20). `day` 0 dark .. 1 full daylight.
void gunfx_draw(const glm::mat4& inv_view, float day,
                const std::function<void(glm::vec3, float, glm::vec3)>& billboard,
                const std::function<void(const glm::vec3*, const float*, const float*, glm::vec3)>& strip3,
                const std::function<float(glm::vec3, float, float)>& min_w,
                const std::function<void(const glm::vec3*, float, float, float, bool)>& flame);
// The smoke the last shots left (fx_ribbon.frag kind 21): from a to b, the half widths there, (share of its life, seed, how dense).
void gunfx_wisps(const std::function<void(glm::vec3, glm::vec3, float, float, glm::vec3)>& draw);
// RELOADING. The player's magazine for that gun (the laser's is not counted).
gunfx::Ammo& gunfx_player_ammo(gunfx::Gun g);
void gunfx_reset_player_ammo(game::Inventory inventory);
// A reload begins: `who` 0 = this machine's player, else an NPC (view + 1). `well`: where the magazine leaves the gun
// (world), `vel` the shooter's velocity, `total` its length (s; the animator's WeaponDef::reload_time), `floor_y` the
// ground under it for the dropped magazine; `local`: its sounds are the player's own (not placed in the world).
void gunfx_reload_begin(uint32_t who, glm::vec3 well, glm::vec3 vel, float total, gunfx::Gun g, float floor_y, bool local);
// Index into gunfx::reload_clips for the weapon that started the reload.
using GunFxSound = std::function<void(int clip, glm::vec3 pos, bool local)>;
using CasingSound = std::function<void(glm::vec3 pos, bool pistol, bool rebound)>;
// Once a frame: the reloads' steps (a sound each; the old magazine dropped at MagOut; the player's magazine full at
// Done). `player_reloading` false ends the player's reload unfinished (a weapon change, the holster); `player_well`
// moves its drop point with the gun.
void gunfx_reload_tick(float dt, bool player_reloading, const glm::mat4& gun_world, glm::vec3 player_well,
                       const GunFxSound& sound, const CasingSound& casing);
void gunfx_hulls(const std::function<void(const glm::mat4&)>& draw);
// The casings and dropped magazines lying or falling (small boxes): model, last frame's model, colour - drawn with the
// moving things in the depth pre-pass and the world pass (world_render.cpp).
void gunfx_bits(const std::function<void(const glm::mat4&, const glm::mat4&, glm::vec4)>& f);
// A round of somebody else went from a to b this step: a faint streak if it passed within 1.5 m of the head.
void gunfx_near_miss(glm::vec3 a, glm::vec3 b);
// Live flashes (tests, the log).
size_t gunfx_flash_count();

}  // namespace vibe
