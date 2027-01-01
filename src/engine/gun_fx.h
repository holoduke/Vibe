#pragma once
// GUNFIRE'S LOOK (2026-12-13, the owner: "Improve shooting visuals. Tracers, flash etc."). Header only, no engine types:
// the numbers are tested (tests/test_gun_fx.cpp, tag [gunfx]); vk_engine/player/gun_fx.cpp turns them into FX-pass
// billboards and strips, light-list lights and GPU particles (casings, the muzzle's smoke, impact dust).
//
// Every shot - the player's (first and third person), another player's, an armed NPC's - makes a MUZZLE FLASH here:
//   - a hot core (a camera-facing disc), a few rays at right angles to the barrel (a star seen from in front; a rifle's
//     muzzle device throws them out of its side ports) and a tongue along the shot (a pistol's short and round, a
//     rifle's long and narrow, a shotgun's wide), each flash turned and sized at random so no two look alike;
//   - it lives 2 - 3 frames (life_s) and is HDR bright, so the bloom haloes it;
//   - a short warm point light in the frame's light list at the muzzle (light_reach, light_power) that lights the
//     shooter, the walls and the ground - light sprites (no shadow ray; kShadowedLights).
// Tracers stay the bullets' own streaks (fx.cpp, a physics body per rifle round): every `tracer_every`th round is
// drawn (a rifle: every 4th, 2026-12-13 the owner: "too thick, not realistic"), the rest not (`tracer_dim` 0); a pistol none.
// Casings: brass flicked out to the right and a little back (casing_launch), drawn as GPU debris particles that fall,
// bounce and rest (gpu_particles.comp); casing_rest_distance says where one comes down on flat ground (tests).
#include <glm/glm.hpp>
#include "game/break_action.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace vibe::gunfx {

enum class Gun : uint8_t { Laser = 0, Rifle = 1, Pistol = 2, Shotgun = 3, Impact = 4, Soldier = 5 };      // (Soldier: the soldiers' service rifle - a three-prong flash hider, 2026-12-14)

struct Style {
    float     life_s;           // how long the flash shows
    float     core_r;           // the core disc's radius (m)
    int       rays;             // rays at right angles to the barrel
    float     ray_len;          // their length (m)
    float     tongue_len;       // the tongue along the shot (m)
    float     tongue_w;         // its half width at the muzzle (m)
    float     bright;           // HDR multiplier of the core
    glm::vec3 tint;             // colour
    float     light_reach;      // the muzzle light's reach (m; 0 none)
    float     light_power;      // its strength at falloff 1
    int       tracer_every;     // every n-th round at full strength
    float     tracer_dim;       // the others' strength 0..1
    float     eject_back;       // the ejection port behind the muzzle (m; 0: no casing)
    float     smoke;            // the muzzle's smoke puff, 0..1
    bool      gas = true;       // burning gas (fx_ribbon.frag kind 20); false: a plain glow (the laser, a strike)
};

inline const Style& style_of(Gun g) {
    static const std::array<Style, 6> k = {{
        //  life   core  rays  ray   tongue  w      bright tint                       reach power  every dim   eject smoke
        { 0.050f, 0.055f, 0,  0.00f, 0.10f, 0.020f, 5.0f, {1.00f, 0.30f, 0.80f},     4.0f, 2.0f,  1, 1.00f, 0.00f, 0.0f, false },   // laser: a small magenta pop
        { 0.050f, 0.090f, 4,  0.16f, 0.42f, 0.045f, 9.0f, {1.00f, 0.70f, 0.32f},     8.0f, 6.0f,  4, 0.00f, 0.36f, 0.6f },   // rifle: a star and a long tongue
        { 0.034f, 0.060f, 3,  0.07f, 0.13f, 0.040f, 7.0f, {1.00f, 0.74f, 0.38f},     5.5f, 4.0f,  0, 0.00f, 0.11f, 0.35f },  // pistol: small and quick
        { 0.060f, 0.140f, 6,  0.12f, 0.30f, 0.110f, 9.0f, {1.00f, 0.66f, 0.28f},     9.0f, 8.0f,  0, 0.00f, 0.00f, 1.0f },   // shotgun: wide
        { 0.030f, 0.050f, 0,  0.00f, 0.00f, 0.000f, 6.0f, {1.00f, 0.80f, 0.50f},     0.0f, 0.0f,  1, 1.00f, 0.00f, 0.0f, false },   // a strike's flash on a hard surface
        { 0.045f, 0.075f, 3,  0.24f, 0.30f, 0.035f, 9.0f, {1.00f, 0.66f, 0.30f},     8.0f, 6.0f,  3, 0.00f, 0.36f, 0.6f },   // soldier's rifle: three long prongs (a flash hider), a shorter tongue, every 3rd a tracer
    }};
    return k[std::min<size_t>(size_t(g), k.size() - 1)];
}

// The flash's strength over its life: full at once, falling to nothing (age, life in seconds).
inline float flash_k(float age, float life) {
    if (!(life > 0.0f) || age >= life || age < 0.0f) return 0.0f;
    const float x = 1.0f - age / life;
    return x * x * (3.0f - 2.0f * x) * 0.5f + x * 0.5f;
}

// BY DAY A GUN'S FLASH IS SMALL (2027-01-01): in ten minutes of filmed pistol and rifle fire in daylight hardly a shot shows one - the gas
// burns for a millisecond, and daylight drowns it. Most shots keep a lick at the muzzle, one in four a flash (by the shot's own `rot`, 0 ..
// 2 pi); in the dark every one is whole. `day` 0 .. 1. And what it throws on the one who fires is lost in the sun.
inline float day_size(float rot, float day) {
    const float u = rot * (1.0f / 6.2831853f);
    return 1.0f + (std::clamp(u < 0.25f ? 0.72f : 0.30f + 0.25f * (u - 0.25f), 0.0f, 1.0f) - 1.0f) * std::clamp(day, 0.0f, 1.0f);
}
inline float day_light(float day) { return 1.0f - 0.78f * std::clamp(day, 0.0f, 1.0f); }

// A small random number source (xorshift; deterministic for tests).
struct Rng {
    uint32_t s = 0x2545F491u;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) * (1.0f / 16777216.0f); }
};

struct Flash {
    glm::vec3 pos{0.0f}, dir{0.0f, 0.0f, -1.0f};
    float     age = 0.0f;
    float     rot = 0.0f;       // the star's turn about the barrel (radians)
    float     scale = 1.0f;     // 0.8 .. 1.25
    float     stretch = 1.0f;   // the tongue's 0.7 .. 1.3
    Gun       gun = Gun::Rifle;
    bool      view_space = false;   // the player's own in first person: pos / dir in the view's frame, so it follows the gun
};

// A fixed pool: a new one writes over the oldest when full (capped, no allocation).
template <class T, size_t N>
struct Ring {
    std::array<T, N> v{};
    std::array<uint8_t, N> live{};
    size_t next = 0;
    T& push(const T& x) {
        size_t at = N;
        for (size_t i = 0; i < N; ++i) if (!live[i]) { at = i; break; }
        if (at == N) { at = next; next = (next + 1) % N; }
        v[at] = x; live[at] = 1;
        return v[at];
    }
    size_t count() const { size_t n = 0; for (uint8_t l : live) n += l; return n; }
    template <class F> void each(F&& f) { for (size_t i = 0; i < N; ++i) if (live[i]) f(v[i]); }
    template <class Dead> void reap(Dead&& dead) { for (size_t i = 0; i < N; ++i) if (live[i] && dead(v[i])) live[i] = 0; }
    static constexpr size_t capacity() { return N; }
};

constexpr size_t kMaxFlashes = 64;
constexpr int    kShadowedLights = 0;      // the nearest muzzle lights with a shadow ray (0: none - a shadowed light of two frames came out magenta on a ceiling through the lamps' shadow filter, 2026-12-13; VIBE_GUNFX_SHADOW=n gives n)
constexpr float  kLightFarM = 220.0f;      // no muzzle light beyond this from the eye
constexpr float  kCasingNearM = 45.0f;     // casings only for shots this near the eye
constexpr float  kSmokeNearM = 70.0f;

inline Flash make_flash(glm::vec3 pos, glm::vec3 dir, Gun g, Rng& r) {
    Flash f;
    f.pos = pos; f.dir = dir; f.gun = g;
    f.rot = r.next() * 6.2831853f;
    f.scale = 0.8f + 0.45f * r.next();
    f.stretch = 0.7f + 0.6f * r.next();
    return f;
}

// Which rounds are tracers: a per-shooter count; full strength on every `every`th round, else `dim`.
struct Cadence {
    uint32_t n = 0;
    float next(const Style& s) {
        if (s.tracer_every <= 0) { ++n; return 0.0f; }      // (no tracers: a pistol, a shotgun)
        const int every = s.tracer_every;
        const bool full = (n++ % uint32_t(every)) == 0;
        return full ? 1.0f : s.tracer_dim;
    }
};

// A casing's launch from the ejection port: mostly to the right (the gun's right, `right`), up and a little back.
inline glm::vec3 casing_launch(glm::vec3 right, glm::vec3 up, glm::vec3 fwd, Rng& r) {
    const float side = 2.2f + 1.4f * r.next();        // m/s
    const float lift = 1.2f + 1.0f * r.next();
    const float back = 0.3f + 0.6f * r.next();
    return right * side + up * lift - fwd * back;
}
// Where a casing launched at `v` from `height` m comes down on flat ground under gravity `g` (horizontal metres
// from the port; first touch, before it bounces).
inline float casing_rest_distance(glm::vec3 v, float height, float g = 9.81f) {
    const float h = std::max(0.0f, height);
    const float t = (v.y + std::sqrt(v.y * v.y + 2.0f * g * h)) / g;
    return glm::length(glm::vec2(v.x, v.z)) * t;
}

// A RICOCHET (2026-12-13): only off something hard (the caller), only when the round meets it grazing - under 15
// degrees (`graze` = sin of the angle to the surface) - and then about half the time (`u` uniform 0..1); nearer 15
// degrees fewer.
inline bool ricochets(float graze, float u) {
    if (!(graze >= 0.0f) || graze > 0.26f) return false;
    return u < 0.6f * (1.0f - graze / 0.26f) + 0.15f;
}

// RELOADING (2026-12-13, the owner: "Reloading"). A magazine per gun (0: no magazine - the laser), counted for the
// player (the officers count theirs on the host: wanted_world.cpp kPistolMag). A reload's steps are fractions of the
// animator's reload_time (WeaponDef::reload_time), at the ENDS OF ITS PHASES (anim ReloadPhase, docs/animation/reload.md,
// 2026-12-13): the magazine drops at the end of MagOut, the pouch at the grab, the click at the end of MagIn, the bolt at
// the end of Chamber - the same fractions the animator uses, so the sounds and the drop land on its motion.
constexpr Gun player_slot(int slot) {
    return slot==4 ? Gun::Shotgun : slot==3 ? Gun::Pistol : slot==2 ? Gun::Rifle : Gun::Laser;
}
inline int mag_size(Gun g) { return g == Gun::Rifle || g == Gun::Soldier ? 30 : g == Gun::Pistol ? 15 : g == Gun::Shotgun ? 2 : 0; }
struct Ammo {
    int size = 0, left = 0;
    explicit Ammo(int n = 0) : size(n), left(n) {}
    bool counted() const { return size > 0; }
    bool can_fire() const { return !counted() || left > 0; }
    bool empty() const { return counted() && left <= 0; }
    bool full() const { return !counted() || left >= size; }
    void shot() { if (counted() && left > 0) --left; }
    void refill() { left = size; }
};
enum class ReloadStep : uint8_t { MagOut = 0, Grab = 1, MagIn = 2, Bolt = 3, Done = 4 };
// Each weapon has four contacts in animation order. Done only refills the magazine.
inline constexpr std::array reload_clips{
    "reload_mag_out", "reload_pouch", "reload_mag_in", "reload_bolt",
    "reload_pistol_mag_out", "reload_pistol_pouch", "reload_pistol_mag_in", "reload_pistol_bolt",
    "rook_open", "rook_eject", "rook_pair", "rook_lock"
};
static_assert(reload_clips.size() == 3 * int(ReloadStep::Done));
constexpr int reload_clip(Gun gun, ReloadStep step) {
    if (step == ReloadStep::Done) return -1;
    const int bank = gun == Gun::Shotgun ? 2 : gun == Gun::Pistol ? 1 : 0;
    return bank * int(ReloadStep::Done) + int(step);
}
// When each step happens, as a fraction of the reload's time (rifle / pistol: the animator's WeaponDef phase ends).
inline float reload_step_at(ReloadStep s, bool pistol = false, bool shotgun = false) {
    if (shotgun) {
        constexpr float at[] = {rook::unlock, rook::eject, rook::seat, rook::lock, 1.f};
        return at[int(s)];
    }
    switch (s) {
        case ReloadStep::MagOut: return pistol ? 0.20f : 0.18f;
        case ReloadStep::Grab:   return pistol ? 0.50f : 0.42f;
        case ReloadStep::MagIn:  return pistol ? 0.88f : 0.68f;
        case ReloadStep::Bolt:   return pistol ? 0.96f : 0.84f;
        default: return 1.0f;
    }
}
// The steps passed going from elapsed `a` to `b` seconds of a reload `total` seconds long: bit i = ReloadStep(i).
inline uint32_t reload_steps(float a, float b, float total, bool pistol = false, bool shotgun = false) {
    uint32_t m = 0;
    if (!(total > 0.0f)) return m;
    for (int i = 0; i <= int(ReloadStep::Done); ++i) {
        const float t = reload_step_at(ReloadStep(i), pistol, shotgun) * total;
        if (a < t && b >= t) m |= 1u << i;
    }
    return m;
}

// When a casing launched at `v` from `height` m first touches flat ground (s; the tinkle).
inline float casing_land_time(glm::vec3 v, float height, float g = 9.81f) {
    const float h = std::max(0.0f, height);
    return (v.y + std::sqrt(v.y * v.y + 2.0f * g * h)) / g;
}

// SPENT BRASS AND DROPPED MAGAZINES as small meshes (2026-12-14, the owner: "the weak points"): a box each, simulated here
// - gravity, a floor (the ground under the shooter), a low bounce with friction and spin, then lying still. Pooled.
struct Bit {
    glm::vec3 pos{0.0f}, vel{0.0f}, axis{0.0f, 0.0f, 1.0f}, spin_axis{1.0f, 0.0f, 0.0f};
    float     spin = 0.0f, angle = 0.0f, floor_y = -1.0e9f, age = 0.0f, life = 20.0f;
    bool      mag = false, resting = false;
    int       bounces = 0;
};
constexpr float kBitGravity = 9.81f;
// One step; returns true on a bounce that should be heard (the first two, fast enough).
inline bool bit_step(Bit& b, float dt) {
    b.age += dt;
    if (b.resting) return false;
    b.vel.y -= kBitGravity * dt;
    b.vel *= std::exp(-0.15f * dt);                    // (air)
    b.pos += b.vel * dt;
    b.angle += b.spin * dt;
    const float half = b.mag ? 0.02f : 0.005f;
    if (b.pos.y < b.floor_y + half) {
        b.pos.y = b.floor_y + half;
        const float vy = -b.vel.y;
        const bool heard = vy > 0.6f && b.bounces < 2;
        const float rest = b.mag ? 0.12f : 0.25f;      // (brass rings and hops a little, a magazine thuds)
        b.vel.y = vy * rest;
        b.vel.x *= 0.55f; b.vel.z *= 0.55f;            // (friction at the touch)
        b.spin *= 0.5f;
        ++b.bounces;
        if (b.vel.y < 0.35f && glm::length(glm::vec2(b.vel.x, b.vel.z)) < 0.25f) {
            b.resting = true; b.vel = glm::vec3(0.0f); b.spin = 0.0f;
            b.spin_axis = glm::vec3(0.0f, 1.0f, 0.0f);      // (lies flat: only its turn about the vertical stays)
            if (b.mag) b.axis = glm::normalize(glm::vec3(b.axis.x + 0.7f, 0.0f, b.axis.z + 0.01f));      // (a magazine falls over onto its side)
        }
        return heard;
    }
    return false;
}

}  // namespace vibe::gunfx
