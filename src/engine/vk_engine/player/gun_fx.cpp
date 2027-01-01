// Gunfire's look, the engine's side (gun_fx_api.h; numbers in engine/gun_fx.h). Muzzle flashes for every shot seen
// (the player's, other players', armed NPCs'), their lights in the frame's light list, casings and muzzle smoke as GPU
// particles, and a strike's flash / chips / dust on hard surfaces. Nothing here goes over the network.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <glm/gtc/matrix_transform.hpp>
#include "engine/vk_engine/player/gun_fx_api.h"
#include "engine/gpu_particles.h"
#include "engine/impact_sparks.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/log.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace vibe {
namespace {
struct GunFxState {
    gunfx::Ring<gunfx::Flash, gunfx::kMaxFlashes> flashes;
    std::array<gunfx::Cadence, 64> cadence{};
    gunfx::Rng rng;
    glm::vec3 eye{0.0f};
    glm::mat4 view{1.0f};
    bool have_next = false;
    gunfx::Gun next_gun = gunfx::Gun::Rifle;
    uint32_t next_key = 0;
    int shots = 0, impacts = 0;
    gunfx::Ammo rifle{ gunfx::mag_size(gunfx::Gun::Rifle) }, pistol{ gunfx::mag_size(gunfx::Gun::Pistol) },
        rook_ammo{2}, none{ 0 };
    gunfx::Ring<gunfx::Bit, 8> hulls;
    struct Reload { uint32_t who = 0; glm::vec3 well{0.0f}, vel{0.0f}; float total = 1.5f, t = 0.0f, floor_y = -1.0e9f; gunfx::Gun gun = gunfx::Gun::Rifle; bool local = false; };
    gunfx::Ring<Reload, 24> reloads;
    struct BitSlot { gunfx::Bit b; glm::mat4 model{1.0f}, prev{1.0f}; bool fresh = true; bool pistol = false; };
    gunfx::Ring<BitSlot, 96> bits;      // (casings and magazines: the oldest goes when full)
    int mags_live = 0;
    float day = 0.0f;      // (gunfx_draw: the frame before, for the lights)
    // near misses: a faint streak where a round passed the head
    struct Near { glm::vec3 a{0.0f}, b{0.0f}; float age = 0.0f; };
    gunfx::Ring<Near, 8> nears;
    struct Wisp { glm::vec3 pos{0.0f}, dir{0.0f}, vel{0.0f}; float seed = 0.0f, age = 0.0f, life = 1.0f, dense = 0.0f, scale = 1.0f; };
    gunfx::Ring<Wisp, 72> wisps;
};
GunFxState& gs() { static GunFxState s; return s; }
bool lg() { static const bool l = std::getenv("VIBE_LOG_GUNFX") != nullptr; return l; }      // VIBE_LOG_GUNFX=1: once a second the live flashes, shots and strikes made
glm::vec3 world_pos(const gunfx::Flash& f, const glm::mat4& inv_view) {
    return f.view_space ? glm::vec3(inv_view * glm::vec4(f.pos, 1.0f)) : f.pos;
}
glm::vec3 world_dir(const gunfx::Flash& f, const glm::mat4& inv_view) {
    return f.view_space ? glm::normalize(glm::vec3(inv_view * glm::vec4(f.dir, 0.0f))) : f.dir;
}
}  // namespace

bool gunfx_on() { static const bool off = std::getenv("VIBE_GUNFX_OLD") != nullptr; return !off; }      // VIBE_GUNFX_OLD=1: the gunfire's look as it was before 2026-12-13 (cube flash, one light at the eye, no casings)

void gunfx_next_shooter(gunfx::Gun g, uint32_t key) { GunFxState& S = gs(); S.have_next = true; S.next_gun = g; S.next_key = key; }
void gunfx_take_next(bool rifle, gunfx::Gun& g, uint32_t& key) {
    GunFxState& S = gs();
    if (S.have_next) { g = S.next_gun; key = S.next_key; S.have_next = false; return; }
    g = rifle ? gunfx::Gun::Rifle : gunfx::Gun::Laser; key = 0;
}
float gunfx_tracer(gunfx::Gun g, uint32_t key) {
    if (!gunfx_on()) return 1.0f;
    return gs().cadence[key % 64].next(gunfx::style_of(g));
}

void gunfx_shot(glm::vec3 muzzle, glm::vec3 dir, gunfx::Gun g, bool view_space, const glm::mat4& view,
                glm::vec3 shooter_vel, float floor_y) {
    if (!gunfx_on()) return;
    GunFxState& S = gs();
    const float dl = glm::length(dir);
    if (!(dl > 1e-4f)) return;
    dir /= dl;
    ++S.shots;
    gunfx::Flash f = gunfx::make_flash(muzzle, dir, g, S.rng);
    if (view_space) { f.view_space = true; f.scale *= 0.6f; f.pos = glm::vec3(view * glm::vec4(muzzle, 1.0f)); f.dir = glm::normalize(glm::vec3(view * glm::vec4(dir, 0.0f))); }
    S.flashes.push(f);
    const gunfx::Style& st = gunfx::style_of(g);
    const float d_eye = glm::distance(muzzle, S.eye);
    const glm::vec3 up0(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = std::abs(dir.y) < 0.98f ? glm::normalize(glm::cross(dir, up0)) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 up = glm::cross(right, dir);
    // the casing: out of the port on the right, a small brass box that falls, bounces low and lies (gun_fx.h Bit)
    if (st.eject_back > 0.0f && d_eye < gunfx::kCasingNearM) {
        GunFxState::BitSlot s;
        s.b.pos = muzzle - dir * (st.eject_back * (view_space ? 0.35f : 1.0f)) + right * 0.03f + up * 0.02f;      // (first person: further out, or it starts beside the lens)
        s.b.vel = gunfx::casing_launch(right, up, dir, S.rng) + shooter_vel;
        s.b.axis = right; s.b.spin_axis = glm::normalize(up + dir * 0.3f); s.b.spin = 25.0f + 20.0f * S.rng.next();
        s.b.floor_y = floor_y; s.b.life = 20.0f; s.b.mag = false;
        s.pistol = g == gunfx::Gun::Pistol;
        S.bits.push(s);
    }
    // the muzzle's smoke: a wisp blown out along the shot, slowing, rising, thinning (more of them over a burst)
    if (st.smoke > 0.0f && d_eye < gunfx::kSmokeNearM)
        S.wisps.push({ muzzle, dir, shooter_vel, S.rng.next(), 0.0f, 0.75f + 0.5f * S.rng.next(), st.smoke });
}

void gunfx_wisp(glm::vec3 pos, glm::vec3 dir, float dense, float scale, float life) {
    GunFxState& S = gs();
    if (!gunfx_on() || glm::distance(pos, S.eye) > gunfx::kSmokeNearM) return;
    S.wisps.push({ pos, dir, glm::vec3(0.0f), S.rng.next(), 0.0f, life * (0.7f + 0.6f * S.rng.next()), dense, scale });
}

bool gunfx_impact(glm::vec3 pos, glm::vec3 n, glm::vec3 incoming, int mat, float floor_y) {
    if (!gunfx_on()) return false;
    GunFxState& S = gs();
    const float nl = glm::length(n);
    n = nl > 1e-4f ? n / nl : glm::vec3(0.0f, 1.0f, 0.0f);
    const auto m = impact_sparks::Mat(mat);
    if (m == impact_sparks::Mat::Earth || m == impact_sparks::Mat::Glass) return false;
    if (glm::distance(pos, S.eye) > 150.0f) return false;
    ++S.impacts;
    if (lg() && S.impacts <= 12) log::infof("[gunfx] strike %d at (%.1f, %.1f, %.1f), material %d, off (%.2f, %.2f, %.2f)", S.impacts, double(pos.x), double(pos.y), double(pos.z), mat, double(n.x), double(n.y), double(n.z));
    if (m == impact_sparks::Mat::Stone || m == impact_sparks::Mat::Metal) {
        gunfx::Flash f = gunfx::make_flash(pos + n * 0.03f, n, gunfx::Gun::Impact, S.rng);
        if (m == impact_sparks::Mat::Metal) f.scale *= 0.85f;
        S.flashes.push(f);
    }
    if (!gpup::on()) return false;
    // a RICOCHET: only a grazing strike on something hard, and not every one - off at a low angle, far slower, a short faint streak
    bool rico = false;
    if (m == impact_sparks::Mat::Stone || m == impact_sparks::Mat::Metal) {
        const float il = glm::length(incoming);
        const glm::vec3 in = il > 1e-4f ? incoming / il : -n;
        const float graze = -glm::dot(in, n);                    // (sin of the angle to the surface)
        if (gunfx::ricochets(graze, S.rng.next())) {
            rico = true;
            glm::vec3 out = in - 2.0f * glm::dot(in, n) * n;     // (the mirror, then flattened toward the surface)
            out = glm::normalize(out - n * (glm::dot(out, n) * 0.5f));
            gpup::Burst b; b.kind = gpup::Spark; b.count = 1;
            b.pos = pos + n * 0.02f; b.vel = out * 70.0f; b.vel_jit = 4.0f;
            b.size = 0.0012f; b.size_jit = 0.2f; b.life = 0.07f; b.life_jit = 0.2f;
            b.color = glm::vec3(1.0f, 0.55f, 0.2f); b.opacity = 0.6f; b.floor_y = floor_y;
            gpup::emit(b);
        }
    }
    if (m == impact_sparks::Mat::Stone) {
        gpup::Burst c; c.kind = gpup::Debris; c.count = 6;      // chips
        c.pos = pos + n * 0.02f; c.pos_jit = glm::vec3(0.02f);
        c.vel = n * 2.4f + glm::vec3(0.0f, 0.5f, 0.0f); c.cone = 0.4f; c.speed_jit = 0.6f;
        c.size = 0.007f; c.size_jit = 0.5f; c.life = 2.0f; c.life_jit = 0.4f;
        c.color = glm::vec3(0.46f, 0.45f, 0.43f); c.floor_y = floor_y;
        gpup::emit(c);
        // the dust: torn plumes thrown off the surface, and a faint haze where they stood (2027-01-01; five soft sprites were five white balls)
        for (int k = 0; k < 3; ++k) {
            const float a = S.rng.next() * 6.2831853f, lean = 0.20f + 0.35f * S.rng.next();
            const glm::vec3 off(std::cos(a), 0.3f, std::sin(a));
            gunfx_wisp(pos + n * 0.01f, glm::normalize(n + off * lean), 0.48f, 0.45f + 0.45f * S.rng.next(), 0.75f);
        }
        gpup::Burst d; d.kind = gpup::Dust; d.count = 2;
        d.pos = pos + n * 0.10f; d.pos_jit = glm::vec3(0.05f);
        d.vel = n * 0.9f; d.vel_jit = 0.4f;
        d.size = 0.05f; d.size_jit = 0.4f; d.life = 0.8f; d.life_jit = 0.3f;      // (dust grows 0.4 m/s at birth)
        d.color = glm::vec3(0.46f, 0.44f, 0.41f); d.opacity = 0.11f; d.floor_y = floor_y;
        gpup::emit(d);
    } else if (m == impact_sparks::Mat::Wood) {
        gpup::Burst c; c.kind = gpup::Debris; c.count = 7;      // splinters
        c.pos = pos + n * 0.02f; c.pos_jit = glm::vec3(0.02f);
        c.vel = n * 3.2f + glm::vec3(0.0f, 1.0f, 0.0f); c.cone = 0.5f; c.speed_jit = 0.6f;
        c.size = 0.010f; c.size_jit = 0.5f; c.life = 2.5f; c.life_jit = 0.4f;
        c.color = glm::vec3(0.55f, 0.40f, 0.24f); c.floor_y = floor_y;
        gpup::emit(c);
        gpup::Burst d; d.kind = gpup::Dust; d.count = 2;
        d.pos = pos + n * 0.06f; d.vel = n * 0.8f; d.vel_jit = 0.3f;
        d.size = 0.07f; d.life = 1.2f; d.color = glm::vec3(0.55f, 0.47f, 0.36f); d.opacity = 0.3f; d.floor_y = floor_y;
        gpup::emit(d);
    } else if (m == impact_sparks::Mat::Metal) {
        // (a thin thread of smoke off the strike, torn as it goes: two soft sprites were two white balls beside the car, 2027-01-01)
        gunfx_wisp(pos + n * 0.01f, n, 0.55f, 0.42f, 0.5f);
    }
    return rico;
}

void gunfx_tick(float dt, glm::vec3 eye) {
    GunFxState& S = gs();
    S.eye = eye;
    S.flashes.each([&](gunfx::Flash& f) { f.age += std::max(0.0f, dt); });
    S.flashes.reap([](const gunfx::Flash& f) { return f.age >= gunfx::style_of(f.gun).life_s; });
    S.wisps.each([&](GunFxState::Wisp& w) { w.age += std::max(0.0f, dt); });
    S.wisps.reap([](const GunFxState::Wisp& w) { return w.age >= w.life; });
    if (lg()) {
        static float acc = 0.0f; acc += dt;
        if (acc >= 1.0f) { acc = 0.0f; log::infof("[gunfx] %zu flashes live; %d shots, %d strikes made", S.flashes.count(), S.shots, S.impacts); }
    }
}

void gunfx_lights(const glm::mat4& inv_view) {
    if (!gunfx_on()) return;
    GunFxState& S = gs();
    struct C { float d; LightIn l; };
    static std::vector<C> c;
    c.clear();
    S.flashes.each([&](const gunfx::Flash& f) {
        const gunfx::Style& st = gunfx::style_of(f.gun);
        if (st.light_reach <= 0.0f) return;
        const float k = gunfx::flash_k(f.age, st.life_s);
        if (k <= 0.01f) return;
        const glm::vec3 p = world_pos(f, inv_view), d = world_dir(f, inv_view);
        const float de = glm::distance(p, S.eye);
        if (de > gunfx::kLightFarM) return;
        LightIn l;
        l.pos = p + d * 0.18f;          // (a little ahead of the muzzle: the gun itself is not blown out or shadowed by its own barrel)
        l.reach = st.light_reach * f.scale;
        l.col = st.tint * (st.light_power * k * f.scale * (st.gas ? gunfx::day_light(S.day) : 1.0f));
        l.size = 0.05f;
        l.falloff = 2.0f;
        l.flags = kVlSprite;
        c.push_back({ de, l });
    });
    std::sort(c.begin(), c.end(), [](const C& a, const C& b) { return a.d < b.d; });
    for (size_t i = 0; i < c.size(); ++i) {
        static const int kSh = [] { const char* e = std::getenv("VIBE_GUNFX_SHADOW"); return e ? std::atoi(e) : gunfx::kShadowedLights; }();      // VIBE_GUNFX_SHADOW=<n>: the nearest n muzzle lights cast a shadow ray (default 0)
        if (int(i) < kSh && c[i].d < 40.0f) c[i].l.flags = kVlShadow;
        light_list_add(c[i].l);
    }
}

void gunfx_draw(const glm::mat4& inv_view, float day,
                const std::function<void(glm::vec3, float, glm::vec3)>& billboard,
                const std::function<void(const glm::vec3*, const float*, const float*, glm::vec3)>& strip3,
                const std::function<float(glm::vec3, float, float)>& min_w,
                const std::function<void(const glm::vec3*, float, float, float, bool)>& flame) {
    if (!gunfx_on()) return;
    GunFxState& S = gs();
    S.day = day;
    S.nears.each([&](const GunFxState::Near& n) {      // (a round that passed the head: a faint thin streak, a few hundredths of a second)
        const float k = 1.0f - n.age / 0.08f;
        const glm::vec3 pts[3] = { n.a, glm::mix(n.a, n.b, 0.7f), n.b };
        const float ws[3] = { min_w(pts[0], 0.002f, 0.4f), min_w(pts[1], 0.004f, 0.7f), min_w(pts[2], 0.003f, 0.5f) };
        const float as[3] = { 0.0f, 0.35f * k, 0.15f * k };
        strip3(pts, ws, as, glm::vec3(1.0f, 0.75f, 0.5f));
    });
    S.flashes.each([&](const gunfx::Flash& f) {
        const gunfx::Style& st = gunfx::style_of(f.gun);
        const float k = gunfx::flash_k(f.age, st.life_s);
        if (k <= 0.0f) return;
        const glm::vec3 d = world_dir(f, inv_view), p = world_pos(f, inv_view) - d * (st.gas && !f.view_space ? 0.035f : 0.0f);      // (the gun has kicked back from where it was fired)
        const float sc = f.scale * (st.gas ? gunfx::day_size(f.rot, day) : 1.0f);
        // BURNING GAS (2027-01-01: the discs and plain strips below bloomed into a yellow ball): a torn burst at the muzzle, the tongue
        // along the shot, a jet out of each port - another shape every shot and every picture of it
        if (st.gas) {
            const float seed = f.rot * 3.7f + f.age * 31.0f, grow = 0.85f + 0.5f * (1.0f - k);
            const glm::vec3 c = p + d * (st.core_r * 0.5f * sc);
            flame(&c, min_w(c, st.core_r * 1.5f * sc * grow, 2.0f), k, seed, true);
            const glm::vec3 t[2] = { p - d * 0.01f, p + d * (st.tongue_len * sc * f.stretch * grow) };
            flame(t, min_w(p, st.tongue_w * 1.9f * sc, 1.2f), k, seed + 1.7f, false);
            const glm::vec3 up0 = std::abs(d.y) < 0.95f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 u = glm::normalize(glm::cross(d, up0)), v = glm::cross(u, d);
            for (int i = 0; i < st.rays; ++i) {
                const float a = f.rot + 6.2831853f * float(i) / float(st.rays), h = 0.55f + 0.45f * std::fabs(std::sin(f.rot * 7.3f + float(i) * 2.1f));
                const glm::vec3 j[2] = { p, p + glm::normalize(u * std::cos(a) + v * std::sin(a) + d * 0.35f) * (st.ray_len * sc * h * grow) };
                flame(j, min_w(p, st.tongue_w * 1.1f * sc, 0.9f), k, seed + 2.3f * float(i + 2), false);
            }
            return;
        }
        // the core: a hot disc just past the muzzle, and a soft halo round it
        const glm::vec3 c = p + d * (st.core_r * 0.6f * sc);
        const float r = min_w(c, st.core_r * sc * (0.65f + 0.35f * k), 2.0f);
        billboard(c, r, st.tint * (st.bright * k));
        billboard(c, r * 2.4f, st.tint * (st.bright * 0.12f * k));
        // the tongue along the shot
        if (st.tongue_len > 0.0f) {
            const float L = st.tongue_len * sc * f.stretch * (0.75f + 0.25f * k);
            const float w = st.tongue_w * sc;
            const glm::vec3 pts[3] = { p, p + d * (L * 0.4f), p + d * L };
            const float ws[3] = { min_w(pts[0], w, 1.2f), min_w(pts[1], w * 0.85f, 1.0f), min_w(pts[2], w * 0.2f, 0.6f) };
            const float as[3] = { 1.8f * k, 1.3f * k, 0.0f };
            strip3(pts, ws, as, st.tint);
        }
        // the rays at right angles to the barrel (a star from in front; a rifle's side ports)
        if (st.rays > 0) {
            const glm::vec3 up0 = std::abs(d.y) < 0.95f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 u = glm::normalize(glm::cross(d, up0)), v = glm::cross(u, d);
            const glm::vec3 base = p + d * 0.015f;
            for (int i = 0; i < st.rays; ++i) {
                const float a = f.rot + 6.2831853f * float(i) / float(st.rays);
                const float h = 0.6f + 0.4f * std::fabs(std::sin(f.rot * 7.3f + float(i) * 2.1f));
                const glm::vec3 rd = u * std::cos(a) + v * std::sin(a);
                const float L = st.ray_len * sc * h * (0.7f + 0.3f * k);
                const float w = st.tongue_w * 0.55f * sc;
                const glm::vec3 pts[3] = { base, base + rd * (L * 0.45f), base + rd * L };
                const float ws[3] = { min_w(pts[0], w, 1.0f), min_w(pts[1], w * 0.6f, 0.8f), min_w(pts[2], w * 0.15f, 0.5f) };
                const float as[3] = { 1.5f * k, 0.9f * k, 0.0f };
                strip3(pts, ws, as, st.tint);
            }
        }
    });
}

void gunfx_wisps(const std::function<void(glm::vec3, glm::vec3, float, float, glm::vec3)>& draw) {
    gs().wisps.each([&](const GunFxState::Wisp& w) {
        const float t = w.age, out = 1.0f - std::exp(-9.0f * t), off = 0.30f * (1.0f - std::exp(-2.5f * t));
        const glm::vec3 up(0.0f, 1.0f, 0.0f), carried = w.vel * (0.3f * (1.0f - std::exp(-3.0f * t)) / 0.9f);
        const float size = (0.6f + 0.6f * w.dense) * w.scale, turn = w.seed * 6.2831853f;
        const glm::vec3 drift = glm::vec3(std::cos(turn), 0.0f, std::sin(turn)) * (0.12f * t);
        const glm::vec3 a = w.pos + w.dir * (0.02f + off * size) + up * (0.30f * t * t) + carried + drift;
        const glm::vec3 b = w.pos + w.dir * ((0.08f + 0.75f * out) * size) + up * (0.10f * t + 0.38f * t * t) + carried + drift * 1.6f;
        const float wide = (0.030f + 0.13f * (1.0f - std::exp(-2.4f * t))) * size;
        draw(a, b, wide * 0.8f, wide, { t / w.life, w.seed * 23.0f, 0.55f * w.dense });
    });
}

gunfx::Ammo& gunfx_player_ammo(gunfx::Gun g) { GunFxState& S = gs(); return g == gunfx::Gun::Rifle ? S.rifle : g == gunfx::Gun::Pistol ? S.pistol : g == gunfx::Gun::Shotgun ? S.rook_ammo : S.none; }

void gunfx_reset_player_ammo(game::Inventory inventory) {
    // Cancel even a reload past its bolt event. Its next tick would
    // otherwise refill the confiscated magazine. Leave NPC reloads alone.
    gs().reloads.reap([](const GunFxState::Reload& r) { return r.who==0; });
    for (int slot = 2; slot <= 4; ++slot) {
        auto& ammo = gunfx_player_ammo(gunfx::player_slot(slot));
        ammo.left = inventory.has(slot) ? ammo.size : 0;
    }
}

void gunfx_reload_begin(uint32_t who, glm::vec3 well, glm::vec3 vel, float total, gunfx::Gun g, float floor_y, bool local) {
    if (!gunfx_on()) return;
    GunFxState& S = gs();
    S.reloads.reap([&](const GunFxState::Reload& r) { return r.who == who; });      // (one at a time per shooter)
    GunFxState::Reload r; r.who = who; r.well = well; r.vel = vel; r.total = std::max(0.3f, total); r.gun = g; r.floor_y = floor_y; r.local = local;
    S.reloads.push(r);
    if (lg()) log::infof("[gunfx] reload %u begins: %.2f s", who, double(r.total));
}

void gunfx_hulls(const std::function<void(const glm::mat4&)>& draw) {
    auto& S = gs();
    S.hulls.each([&](const gunfx::Bit& b) {
        if (glm::distance(b.pos,S.eye)>10.f) return;
        const glm::vec3 z = glm::normalize(b.axis);
        const glm::vec3 x = glm::normalize(glm::cross(std::abs(z.y)<.98f ? glm::vec3(0,1,0) : glm::vec3(1,0,0),z));
        const glm::mat4 basis(glm::vec4(x,0),glm::vec4(glm::cross(z,x),0),glm::vec4(z,0),glm::vec4(0,0,0,1));
        const auto m = glm::rotate(glm::translate(glm::mat4(1),b.pos),b.angle,b.spin_axis)*basis;
        draw(glm::translate(m,glm::vec3(0,0,.032f)));
    });
}

void gunfx_reload_tick(float dt, bool player_reloading, const glm::mat4& gun_world, glm::vec3 player_well,
                       const GunFxSound& sound, const CasingSound& casing) {
    GunFxState& S = gs();
    dt = std::max(0.0f, dt);
    S.reloads.each([&](GunFxState::Reload& r) {
        const bool pair = r.gun == gunfx::Gun::Shotgun;
        if (r.who == 0) {
            // (the body's reload ended: full if it got past the bolt - its clock and ours end within a frame of each other -,
            //  else it was broken off - a weapon change, the holster - and the magazine stays as it was)
            if (!player_reloading) { if (r.t >= r.total * gunfx::reload_step_at(gunfx::ReloadStep::Bolt, r.gun == gunfx::Gun::Pistol, pair)) gunfx_player_ammo(r.gun).refill(); r.t = 1.0e9f; return; }
            r.well = player_well;
        }
        // (the steps at the animator's phase ends, as fractions of its reload_time - gun_fx.h reload_step_at)
        const uint32_t m = gunfx::reload_steps(r.t, r.t + dt, r.total, r.gun == gunfx::Gun::Pistol, pair);
        r.t += dt;
        const bool heard = r.local || glm::distance(r.well, S.eye) < 40.0f;
        if (heard && sound) {
            for (int i = 0; i < int(gunfx::ReloadStep::Done); ++i) {
                if (!(m & (1u << i))) continue;
                const int clip = gunfx::reload_clip(r.gun, gunfx::ReloadStep(i));
                sound(clip, r.well, r.local);
                if (lg()) log::infof("[gunfx] reload %u %s at %.3f s", r.who, gunfx::reload_clips[clip], double(r.t));
            }
        }
        if (pair && (m & 2u)) {
            const glm::mat3 frame = glm::mat3(gun_world)*glm::mat3(rook::barrels(rook::eject));
            for (int side : {-1,1}) {
                gunfx::Bit b;
                b.axis = glm::normalize(frame[2]);
                b.pos = glm::vec3(gun_world*glm::vec4(rook::origin+rook::socket(rook::eject,side,.016f),1)) - b.axis*.032f;
                b.vel = r.vel + b.axis*(1.85f+.12f*side) + glm::normalize(frame[0])*(side*1.14f);
                b.spin_axis = glm::normalize(frame[0]+frame[1]*(.2f*side));
                b.spin = 12.f+side*2.f;
                b.floor_y = r.floor_y+.006f;
                b.life = 7.f;
                S.hulls.push(b);
            }
        }
        if (!pair && (m & 1u) && glm::distance(r.well, S.eye) < 80.0f) {      // the old magazine falls out and lies a while (a small dark box, gun_fx.h Bit)
            GunFxState::BitSlot s;
            s.b.pos = r.well; s.b.vel = r.vel + glm::vec3(0.0f, -0.5f, 0.0f);
            s.b.axis = glm::vec3(0.0f, 1.0f, 0.0f); s.b.spin_axis = glm::vec3(1.0f, 0.0f, 0.0f); s.b.spin = 1.5f;
            s.b.floor_y = r.floor_y; s.b.life = 40.0f; s.b.mag = true;
            s.pistol = r.gun == gunfx::Gun::Pistol;
            S.bits.push(s);
        }
        if ((m & 16u) && r.who == 0) gunfx_player_ammo(r.gun).refill();
    });
    S.reloads.reap([](const GunFxState::Reload& r) { return r.t >= r.total; });
    S.hulls.each([&](gunfx::Bit& b) {
        if (gunfx::bit_step(b,dt) && casing) casing(b.pos,false,b.bounces>1);
        if (b.resting && b.axis.y != 0.f) {
            b.axis = glm::normalize(glm::vec3(b.axis.x+.08f,0,b.axis.z+.01f));
            b.angle = 0.f;
        }
    });
    S.hulls.reap([](const gunfx::Bit& b){ return b.age>=b.life; });
    // Use the physical contact time and position for both the landing and the quieter rebound.
    S.bits.each([&](GunFxState::BitSlot& s) {
        const bool heard = gunfx::bit_step(s.b, dt);
        if (heard && !s.b.mag && casing) casing(s.b.pos, s.pistol, s.b.bounces > 1);
        const glm::vec3 size = s.b.mag ? (s.pistol ? glm::vec3(0.022f, 0.075f, 0.030f) : glm::vec3(0.026f, 0.11f, 0.055f))
                                       : (s.pistol ? glm::vec3(0.009f, 0.019f, 0.009f) : glm::vec3(0.010f, 0.045f, 0.010f));
        // (the box's long side along `axis`, turned by `angle` about `spin_axis`)
        const glm::vec3 y = glm::normalize(s.b.axis);
        const glm::vec3 x = std::abs(y.y) < 0.95f ? glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), y)) : glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::vec3 z = glm::cross(x, y);
        const glm::mat4 basis(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
        const glm::mat4 m = glm::translate(glm::mat4(1.0f), s.b.pos) * glm::rotate(glm::mat4(1.0f), s.b.angle, glm::normalize(s.b.spin_axis)) * basis * glm::scale(glm::mat4(1.0f), size);
        s.prev = s.fresh ? m : s.model; s.model = m; s.fresh = false;
    });
    S.bits.reap([](const GunFxState::BitSlot& s) { return s.b.age >= s.b.life; });
    S.nears.each([&](GunFxState::Near& n) { n.age += dt; });
    S.nears.reap([](const GunFxState::Near& n) { return n.age > 0.08f; });
}

void gunfx_bits(const std::function<void(const glm::mat4&, const glm::mat4&, glm::vec4)>& f) {
    if (!gunfx_on()) return;
    gs().bits.each([&](const GunFxState::BitSlot& s) {
        if (s.fresh) return;
        f(s.model, s.prev, s.b.mag ? glm::vec4(0.05f, 0.052f, 0.056f, 1.0f) : glm::vec4(0.80f, 0.58f, 0.24f, 1.0f));
    });
}

void gunfx_near_miss(glm::vec3 a, glm::vec3 b) {
    if (!gunfx_on()) return;
    GunFxState& S = gs();
    const glm::vec3 ab = b - a;
    const float l2 = glm::dot(ab, ab);
    if (l2 < 1e-6f) return;
    const float t = glm::clamp(glm::dot(S.eye - a, ab) / l2, 0.0f, 1.0f);
    const glm::vec3 c = a + ab * t;
    if (glm::distance(c, S.eye) > 1.5f || t <= 0.0f || t >= 1.0f) return;      // (only a round that passes the head within 1.5 m in this step)
    const glm::vec3 d = ab / std::sqrt(l2);
    S.nears.push({ c - d * 2.5f, c + d * 1.0f, 0.0f });
}

size_t gunfx_flash_count() { return gs().flashes.count(); }

}  // namespace vibe
