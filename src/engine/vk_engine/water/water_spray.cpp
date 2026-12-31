// Spray and mist where water is thrown into the air (after the reference game's spray: short-lived
// droplets and a soft sheet of mist lit by the sun, glowing when the sun is behind it):
//   * at the foot of the stream's falls - by the fall's height and the width pouring over it;
//   * where the current runs hard into a stone, a rock or a pier (faster than 1 m/s; the current is
//     the shallow-water solver's inside its window - water_flow_at);
//   * where a wave runs into a rock in the sea by the cliffs (nature/sea_rocks.cpp knows where they stand);
//   * off the open sea's whitecaps in a strong wind (from 12 m/s), blown down the wind.
// CPU particles near the eye (within 90 m), drawn by render_fx: droplets as streaks (kind 4), the
// mist as soft billboards (kind 8, fx_ribbon.frag). Rates: engine/water_solver_cpu.h.
// Switch: VIBE_NO_SPRAY=1. Hook: VIBE_LOG_SPRAY=1 (once a second: emitters, droplets, mist puffs).
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/globe.h"
#include "engine/cpu_prof.h"

#include <unordered_map>
#include "engine/water_course.h"
#include "engine/fall_sheet.h"
#include "engine/river_channel.h"
#include "engine/water_solver_cpu.h"
#include "engine/surf_wave.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace vibe {

namespace {
constexpr size_t kMaxDrops = 3500;
constexpr size_t kMaxMist = 170;
constexpr size_t kMaxCrowns = 140, kMaxBreakers = 72;
constexpr float  kReach = 90.0f;

struct Drop { glm::vec3 p, v; float t, life, size, floor; };      // (floor: the surface it was thrown from - it falls back to that, a metre or two away at most; looking the surface and the ground up for every droplet every frame was 0.85 ms)
struct Mist { glm::vec3 p, v; float t, life, r, a, seed; };
struct Crown { glm::vec3 p, v; float t, life, w, h, seed; };                              // (torn white water thrown up by a breaking wave)
struct Breaker { glm::vec2 q, up; float t, brk, eta, lv, ground, slope; uint32_t turn; };      // (a piece of a front that is breaking now: it rides in with it)
struct Spray {
    std::vector<Drop> drops;
    std::vector<Mist> mist;
    std::vector<Crown> crowns;
    std::vector<Breaker> breakers;
    std::vector<glm::vec3> hits;      // (where a wave has burst on a rock: x, z, seconds ago)
    uint32_t tick = 0;
    uint32_t rng = 0x9E3779B9u;
    float log_t = 0.0f;
    int emitters = 0;
    std::vector<glm::vec4> obs;
} g_sp;

float rnd() { uint32_t& s = g_sp.rng; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) * (1.0f / 16777216.0f); }
float rr(float a, float b) { return a + (b - a) * rnd(); }
// How many to emit this tick for a rate (/s): the whole part, and the rest by chance.
int count(float rate, float dt) { const float n = rate * dt; const int k = int(n); return k + (rnd() < n - float(k) ? 1 : 0); }
}  // namespace

void WaterSys::tick_water_spray(float dt) {
    static const bool off = std::getenv("VIBE_NO_SPRAY") != nullptr, lg = std::getenv("VIBE_LOG_SPRAY") != nullptr;
    Spray& S = g_sp;
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    S.emitters = 0;
    if (!off && eng.rt_.water_enabled && globe::current().home) {
        auto drop = [&](glm::vec3 p, glm::vec3 v, float size, float life) {
            if (S.drops.size() < kMaxDrops) S.drops.push_back(Drop{ p, v, 0.0f, life, size, p.y - 0.06f });
        };
        auto puff = [&](glm::vec3 p, glm::vec3 v, float r, float a, float life) {
            if (S.mist.size() < kMaxMist) S.mist.push_back(Mist{ p, v, 0.0f, life, r, a, rr(0.0f, 100.0f) });
        };
        // ---- the stream's falls: at the foot of each step within reach
        const wc::Course& st = wc::stream(eng.rt_.water_level);
        static bool listed = false;
        if (lg && !listed && st.ok) {
            listed = true;
            for (size_t k = 0; k + 1 < st.pts.size(); ++k)
                if (wc::joined(st, int(k)) && st.pts[k + 1].w < 0.0f && st.pts[k].z - st.pts[k + 1].z >= 0.25f)
                    log::infof("[spray] the stream's step %zu: %.2f m at (%.1f, %.2f, %.1f)", k, double(st.pts[k].z - st.pts[k + 1].z), double(st.pts[k + 1].x), double(st.pts[k + 1].z), double(st.pts[k + 1].y));
        }
        for (size_t k = 0; st.ok && k + 1 < st.pts.size(); ++k) {
            const glm::vec4 A = st.pts[k], B = st.pts[k + 1];
            if (B.w >= 0.0f || !wc::joined(st, int(k))) continue;                       // (only a segment that ends in a step)
            const float fall = A.z - B.z;
            const glm::vec2 a(A), b(B);
            if (fall < 0.25f || glm::distance(b, glm::vec2(eye.x, eye.z)) > kReach) continue;
            const glm::vec2 d = glm::normalize(b - a), n(-d.y, d.x);
            const float hw = std::abs(B.w);
            const float rate = sw::spray_rate_fall(fall, 1.6f * hw);
            // (where the water lands: a brook's falls at the segment's end; a river's lip runs slantwise anywhere along it)
            const auto foot_at = [&](float across, float on) {
                if (hw <= 7.0f) return b + n * across + d * on;
                float al = 0.0f, fl = 0.0f; wc::lip_at(st, int(k), across, al, fl);
                return a + n * across + d * (al + fl + on);
            };
            ++S.emitters;
            if (lg && S.log_t <= 0.0f) log::infof("[spray] a fall of %.2f m at (%.1f, %.2f, %.1f), flowing (%.2f, %.2f)", double(fall), double(b.x), double(B.z), double(b.y), double(d.x), double(d.y));
            for (int i = count(rate, dt); i > 0; --i) {
                const glm::vec2 q = foot_at(rr(-0.8f, 0.8f) * hw, rr(-0.2f, 0.6f));
                const float y = water_surface_y(q.x, q.y);
                const float up = rr(1.2f, 3.4f) * std::sqrt(std::min(fall, 3.0f));
                const glm::vec2 h = d * rr(0.2f, 1.6f) + n * rr(-0.8f, 0.8f);
                drop(glm::vec3(q.x, y + 0.05f, q.y), glm::vec3(h.x, up, h.y), rr(0.0025f, 0.006f), rr(0.8f, 1.6f));
            }
            // (the mist: a soft sheet hanging over the foot, rising and drifting down the stream)
            // (2026-11-26, the owner's "big white fog" by the rapid: the puffs were 0.6 - 2 m, 10 - 20 %
            //  opaque, lived 3.5 s and grew 2.4x - a bank of fog over every step. Now only a real fall
            //  (>= 0.5 m) mists, the puffs are small, faint and gone in a second or two.)
            const int nm = fall >= 0.5f ? count(0.6f * std::min(fall, 3.0f) * std::clamp(hw, 0.5f, 2.0f), dt) : 0;
            for (int i = nm; i > 0; --i) {
                const glm::vec2 q = foot_at(rr(-0.6f, 0.6f) * hw, rr(0.0f, 0.8f));
                puff(glm::vec3(q.x, water_surface_y(q.x, q.y) + rr(0.05f, 0.3f) * std::sqrt(fall), q.y),
                     glm::vec3(d.x * 0.4f, rr(0.10f, 0.30f), d.y * 0.4f), rr(0.3f, 0.6f) * std::sqrt(std::min(fall, 3.0f)), rr(0.04f, 0.08f), rr(1.0f, 1.8f));
            }
            // (2026-12-24: tons of water landing. A river's big falls throw spray in bursts, a place at a time, that arch out over the
            //  pool, and the wind of the fall drives a low smoke of drops off the foot downstream - low and thin: no white wall)
            if (hw > 7.0f && fall > 2.0f) {
                const float big = std::min(fall / 5.0f, 1.6f);
                for (int i = count(1.6f * big, dt); i > 0; --i) {
                    const float across = rr(-0.9f, 0.9f) * hw, push = rr(0.6f, 1.3f);
                    for (int j = 0; j < 14; ++j) {
                        const glm::vec2 q = foot_at(across + rr(-0.5f, 0.5f), rr(-0.1f, 0.5f));
                        const glm::vec2 h = d * (rr(1.0f, 3.6f) * push) + n * rr(-1.3f, 1.3f);
                        drop(glm::vec3(q.x, water_surface_y(q.x, q.y) + 0.05f, q.y), glm::vec3(h.x, rr(2.5f, 5.2f) * push * std::sqrt(big), h.y), rr(0.004f, 0.010f), rr(0.9f, 1.7f));
                    }
                }
                for (int i = count(5.0f * big, dt); i > 0; --i) {
                    const glm::vec2 q = foot_at(rr(-0.9f, 0.9f) * hw, rr(0.2f, 1.8f));
                    puff(glm::vec3(q.x, water_surface_y(q.x, q.y) + rr(0.1f, 0.6f), q.y), glm::vec3(d.x * rr(0.8f, 1.9f), rr(0.10f, 0.45f), d.y * rr(0.8f, 1.9f)), rr(0.6f, 1.3f), rr(0.035f, 0.07f), rr(1.4f, 2.6f));
                }
            }
            // (2026-11-27, a WATERFALL - a fall over 1.2 m, its face near sheer: water_course.cpp - also
            //  breathes a veil of mist up its foot: puffs rising along the face, larger and a little longer
            //  lived, still faint)
            // (2026-11-28, the owner at the stream's mouth: "expect much more foam there, not white fog" -
            //  the veil stood as a white column up the face. Half as many puffs, fainter, kept low: the
            //  foot's white is the water's own foam now - terrain_rm_main_water.glsl THE PLUNGE)
            // (2026-11-28: the veil is in the fog volume now - froxel_fog.comp, the falls' mist - lit and in depth;
            //  the cards are gone, as in the reference: droplets only)
            const int nw = 0;
            for (int i = nw; i > 0; --i) {
                const glm::vec2 q = b + n * rr(-0.7f, 0.7f) * hw + d * rr(-0.3f, 1.2f);
                puff(glm::vec3(q.x, water_surface_y(q.x, q.y) + rr(0.05f, 0.3f) * fall, q.y),
                     glm::vec3(d.x * 0.5f, rr(0.15f, 0.4f), d.y * 0.5f), rr(0.4f, 0.8f) * std::sqrt(std::min(fall, 4.0f)), rr(0.015f, 0.035f), rr(1.0f, 1.8f));
            }
        }
        // ---- the river's three rapids (water_level.glsl wl_profile: 0.31 m over 4 m and a jump, at 700, 1250
        //      and 1800 m down the course) and the feet of the stream's steep fast sheets: where the
        //      water tumbles (terrain_rm_main_water.glsl TUMBLING WATER) it throws droplets up off the
        //      jump at the foot, over its fast middle, and a faint low mist drifts down from it.
        static const bool no_tumble = std::getenv("VIBE_NO_TUMBLE") != nullptr;
        if (!no_tumble) {
            for (const float s0 : { 700.0f, 1250.0f, 1800.0f }) {
                glm::vec2 d;
                const glm::vec2 c = world_river_centre(s0 + 5.0f, &d);
                if (glm::distance(c, glm::vec2(eye.x, eye.z)) > kReach) continue;
                RiverChannel ch;
                const float hw = world_river_channel(c.x, c.y, ch) ? std::clamp(ch.W, 3.0f, 16.0f) : 7.0f;
                const float sp = glm::length(water_river_flow(c.x, c.y));
                if (sp < 0.6f) continue;
                ++S.emitters;
                if (lg && S.log_t <= 0.0f) log::infof("[spray] the river's rapid at %.0f m: (%.1f, %.1f), half width %.1f, %.2f m/s", double(s0), double(c.x), double(c.y), double(hw), double(sp));
                const glm::vec2 n(-d.y, d.x);
                for (int i = count(9.0f * std::min(sp, 3.0f) * (hw / 7.0f), dt); i > 0; --i) {
                    const glm::vec2 q = c + n * (rr(-0.55f, 0.55f) * hw) + d * rr(-4.0f, 6.0f);
                    if (!water_at(q.x, q.y)) continue;
                    const glm::vec2 h = d * rr(0.3f, 1.2f) * sp * 0.5f + n * rr(-0.5f, 0.5f);
                    drop(glm::vec3(q.x, water_surface_y(q.x, q.y) + 0.03f, q.y), glm::vec3(h.x, rr(0.8f, 2.0f), h.y), rr(0.002f, 0.005f), rr(0.4f, 0.9f));
                }
                // (2026-11-27, third round, the owner: "still white fog in the river" - the tripled mist read as
                //  fog over the whole reach: now a light spray at the jump's foot only - few, small, faint, low,
                //  short-lived puffs within a third of the width round the fast middle)
                for (int i = count(0.5f * std::min(sp, 3.0f) * (hw / 7.0f), dt); i > 0; --i) {
                    const glm::vec2 q = c + n * (rr(-0.3f, 0.3f) * hw) + d * rr(-2.0f, 1.5f);
                    if (!water_at(q.x, q.y)) continue;
                    puff(glm::vec3(q.x, water_surface_y(q.x, q.y) + rr(0.03f, 0.15f), q.y), glm::vec3(d.x * sp * 0.4f, rr(0.05f, 0.15f), d.y * sp * 0.4f),
                         rr(0.25f, 0.5f), rr(0.015f, 0.03f), rr(0.7f, 1.2f));
                }
            }
            // (the stream: a run steeper than 1 in 8 that ends on a flatter one - the foot of a sheet)
            for (size_t k = 1; st.ok && k + 1 < st.pts.size(); ++k) {
                const glm::vec4 A = st.pts[k - 1], B = st.pts[k], C = st.pts[k + 1];
                if (B.w < 0.0f || C.w < 0.0f) continue;                    // (steps have their own, above)
                const glm::vec2 a(A), b(B), cc(C);
                const float la = std::max(glm::distance(a, b), 0.5f), lb = std::max(glm::distance(b, cc), 0.5f);
                const float s1 = (A.z - B.z) / la, s2 = (B.z - C.z) / lb;
                if (s1 < 0.12f || s2 > 0.6f * s1 || glm::distance(b, glm::vec2(eye.x, eye.z)) > kReach) continue;
                const float sp = std::min(0.75f + 3.0f * s1 / std::sqrt(1.0f + s1 * s1), 4.5f);
                if (sp < 1.2f) continue;
                ++S.emitters;
                const glm::vec2 dd = glm::normalize(cc - b), n(-dd.y, dd.x);
                const float hw = std::abs(B.w);
                for (int i = count(6.0f * (sp - 1.0f) * std::clamp(hw, 0.5f, 3.0f), dt); i > 0; --i) {
                    const glm::vec2 q = b + n * (rr(-0.6f, 0.6f) * hw) + dd * rr(-0.3f, 1.5f);
                    const glm::vec2 h = dd * rr(0.3f, 1.0f) * sp * 0.4f + n * rr(-0.4f, 0.4f);
                    drop(glm::vec3(q.x, water_surface_y(q.x, q.y) + 0.03f, q.y), glm::vec3(h.x, rr(0.6f, 1.6f), h.y), rr(0.002f, 0.004f), rr(0.3f, 0.7f));
                }
            }
        }
        {CPU_SCOPE("+sp-obs-find");
        // ---- stones, rocks and piers the current runs into
        S.obs.clear();
        water_bed_obstacles(glm::vec2(eye.x, eye.z), 60.0f, S.obs);
        }
        CPU_SCOPE("+sp-obs");
        // (what the water does at each stone - its current, the point upstream of it, the surface and
        //  speed there - does not change from frame to frame: worked out once and kept for two
        //  seconds, each stone on its own clock. It was five water queries a stone every frame, 0.6 ms
        //  among the stream's boulders.)
        struct ObsWater { uint64_t frame = 0; bool ok = false; glm::vec2 fd{ 0.0f }, up{ 0.0f }; float ys = 0.0f, sp = 0.0f; };
        static std::unordered_map<uint64_t, ObsWater> obs_water;
        if (obs_water.size() > 4096) obs_water.clear();
        for (const glm::vec4& o : S.obs) {
            const float r = o.z;
            const glm::vec2 c(o.x, o.y);
            if (glm::distance(c, glm::vec2(eye.x, eye.z)) > 60.0f) continue;
            const uint64_t key = (uint64_t(uint32_t(int32_t(std::floor(c.x * 4.0f)))) << 32) ^ uint64_t(uint32_t(int32_t(std::floor(c.y * 4.0f))));
            ObsWater& ow = obs_water[key];
            if (ow.frame == 0 || eng.frame_number_ > ow.frame + 120 + (key % 31)) {
                ow.frame = eng.frame_number_ + 1; ow.ok = false;
                const glm::vec2 fl0 = water_course_flow(c.x, c.y);
                const float sp0 = glm::length(fl0);
                if (sp0 >= 0.5f) {
                    ow.fd = fl0 / sp0;
                    ow.up = c - ow.fd * (r + 0.35f);           // (just upstream of its face)
                    if (water_at(ow.up.x, ow.up.y)) {
                        ow.ys = water_surface_y(ow.up.x, ow.up.y);
                        ow.sp = glm::length(water_flow_at(ow.up.x - ow.fd.x * 0.6f, ow.up.y - ow.fd.y * 0.6f));
                        ow.ok = true;
                    }
                }
            }
            if (!ow.ok) continue;
            const glm::vec2 fd = ow.fd, up = ow.up;
            const float ys = ow.ys, sp = ow.sp;
            if (o.w < 5e4f && o.w + r < ys + 0.05f) continue;      // (a stone under the water throws no spray)
            const float rate = sw::spray_rate_rock(sp, r);
            if (rate <= 0.0f) continue;
            ++S.emitters;
            const glm::vec2 n(-fd.y, fd.x);
            for (int i = count(rate, dt); i > 0; --i) {
                const glm::vec2 q = up + n * rr(-0.9f, 0.9f) * r;
                const glm::vec2 h = -fd * rr(0.0f, 0.6f) + n * rr(-0.7f, 0.7f);
                drop(glm::vec3(q.x, ys + 0.03f, q.y), glm::vec3(h.x, rr(0.8f, 2.2f) * std::sqrt(sp - 0.9f), h.y), rr(0.002f, 0.005f), rr(0.5f, 1.1f));
            }
            // (mist only where the water hits hard - over 2 m/s -, small, faint and brief)
            for (int i = sp > 2.0f ? count(0.15f * (sp - 2.0f) * std::clamp(r, 0.3f, 1.5f), dt) : 0; i > 0; --i)
                puff(glm::vec3(up.x, ys + 0.15f, up.y), glm::vec3(fd.x * 0.3f, 0.2f, fd.y * 0.3f), rr(0.2f, 0.4f) * std::clamp(r, 0.5f, 1.5f), rr(0.03f, 0.06f), rr(0.7f, 1.3f));
        }
        // ---- the open sea's whitecaps in a strong wind
        const glm::vec4 W = eng.env_->water_wind;
        const float rate = sw::spray_rate_sea(W.z);
        if (rate > 0.0f) {
            const glm::vec2 wd(W.x, W.y);
            for (int i = count(rate, dt); i > 0; --i) {
                const float a = rr(0.0f, 6.2831853f), dd = std::sqrt(rnd()) * 70.0f + 6.0f;
                const glm::vec2 q(eye.x + std::cos(a) * dd, eye.z + std::sin(a) * dd);
                if (water_sea_weight(q.x, q.y) < 0.5f || !water_at(q.x, q.y)) continue;
                ++S.emitters;
                const float y = water_surface_y(q.x, q.y);
                for (int j = 0; j < 10; ++j) {
                    const glm::vec2 h = wd * (W.z * rr(0.25f, 0.5f)) + glm::vec2(rr(-1.0f, 1.0f), rr(-1.0f, 1.0f));
                    drop(glm::vec3(q.x + rr(-0.8f, 0.8f), y + 0.1f, q.y + rr(-0.8f, 0.8f)), glm::vec3(h.x, rr(1.0f, 3.0f), h.y), rr(0.002f, 0.005f), rr(0.6f, 1.4f));
                }
                puff(glm::vec3(q.x, y + 0.4f, q.y), glm::vec3(wd.x * W.z * 0.35f, 0.2f, wd.y * W.z * 0.35f), rr(1.2f, 2.6f), rr(0.08f, 0.16f), rr(1.5f, 2.8f));
            }
        }
    }
    // ---- THE SURF'S BREAKERS (shaders/water_surf.glsl; CPU twin engine/surf_wave.h). 2026-12-22: the spray belongs to the
    //      waves. It came off random places that happened to be white this frame, eight droplets each; now a place that
    //      breaks becomes a BREAKER - it rides in with its front at the front's own speed (surf::front_speed), is put back
    //      on the crest as it goes, and dies when the front stops breaking. A breaker throws:
    //        * droplets and heavier gobbets off the lip, forward with the wave and up, by its height;
    //        * crowns of torn white water (fx_ribbon.frag kind 14, tint.z = 2) - one burst as it breaks, then smaller ones
    //          along the bore; on a steep shore (rocks, a sea wall) both go up two to three times as high;
    //        * a mist the wind takes off the crest (more of it the harder it blows).
    if (!off && eng.rt_.water_enabled && globe::current().home) {
        static const bool no_surf = [] { const char* e = std::getenv("VIBE_NO_SURF"); return e && *e && *e != '0'; }();
        const glm::vec4 W4 = eng.env_->water_wind;
        const float Ws = std::max(W4.z, eng.env_->sea_wind);
        const float wk = std::clamp((Ws - 5.0f) / 5.0f, 0.0f, 1.0f);      // (the mist's share: none in a breeze)
        const glm::vec2 wd(W4.x, W4.y);
        const float R = surf::reach(Ws);
        // What the surf does at q: false where there is none.
        struct At { float brk, eta, lv, ground, slope; glm::vec2 up; };
        auto look = [&](glm::vec2 q, At& o) {
            o.lv = eng.rt_.water_level + water_level_off(q.x, q.y);
            o.ground = eng.sample_terrain_height(q.x, q.y);
            const float depth = o.lv - o.ground;
            if (depth <= 0.05f || depth > 3.5f || water_sea_weight(q.x, q.y) < 0.5f) return false;
            const glm::vec2 g(eng.sample_terrain_height(q.x + 1.0f, q.y) - o.ground, eng.sample_terrain_height(q.x, q.y + 1.0f) - o.ground);
            o.slope = glm::length(g);
            o.up = o.slope > 1e-4f ? g / o.slope : glm::vec2(0.0f);
            o.eta = surf_eta(q.x, q.y, -depth, o.slope, eng.anim_time_, Ws, eng.env_->water_drift, &o.brk);
            return true;
        };
        auto crown = [&](glm::vec3 p, glm::vec3 v, float w, float h, float life) {
            if (S.crowns.size() < kMaxCrowns) S.crowns.push_back(Crown{ p, v, 0.0f, life, w, h, rr(0.0f, 50.0f) });
        };
        const glm::vec2 eye2(eye.x, eye.z);
        const RocksSys& rocks = eng.sys<RocksSys>();
        // new breakers: places tried at random round the eye, more of them near it
        for (int i = 0; !no_surf && i < 72 && S.breakers.size() < kMaxBreakers; ++i) {
            const float a = rr(0.0f, 6.2831853f), dd = std::pow(rnd(), 0.65f) * 62.0f;
            const glm::vec2 q = eye2 + glm::vec2(std::cos(a), std::sin(a)) * dd;
            bool taken = false;
            for (const Breaker& b : S.breakers) if (glm::dot(b.q - q, b.q - q) < 1.6f * 1.6f) { taken = true; break; }
            At o;
            if (taken || rocks.sea_rock_gap(q.x, q.y) < 0.3f || !look(q, o) || o.brk < 0.3f) continue;
            S.breakers.push_back(Breaker{ q, o.up, 0.0f, o.brk, o.eta, o.lv, o.ground, o.slope, uint32_t(S.tick % 3u) });
        }
        ++S.tick;
        for (size_t i = 0; i < S.breakers.size();) {
            Breaker& b = S.breakers[i];
            const float D = std::max(b.lv - b.ground, 0.05f) / std::max(b.slope, 0.004f);
            const float c = std::min(surf::front_speed(D, R), 7.0f);
            b.q += b.up * (c * dt);
            b.t += dt;
            bool dead = no_surf || b.t > 9.0f || rocks.sea_rock_gap(b.q.x, b.q.y) < 0.3f || glm::distance(b.q, eye2) > 75.0f;
            if (!dead && (S.tick + b.turn) % 3u == 0u) {      // (each looked at every third tick: here and half a metre either way, to stay on the crest)
                At best{}; best.brk = -1.0f; glm::vec2 at = b.q;
                for (const float s : { 0.0f, 0.5f, -0.5f }) { At o; const glm::vec2 q = b.q + b.up * s; if (look(q, o) && o.brk > best.brk) { best = o; at = q; } }
                if (best.brk < 0.14f) dead = true;
                else { b.q = at; b.up = best.up; b.brk = best.brk; b.eta = best.eta; b.lv = best.lv; b.ground = best.ground; b.slope = best.slope; }
            }
            if (dead) { S.breakers[i] = S.breakers.back(); S.breakers.pop_back(); continue; }
            ++S.emitters;
            const float dist = glm::distance(glm::vec3(b.q.x, b.lv, b.q.y), eye);
            const float near_k = 1.0f - glm::smoothstep(18.0f, 60.0f, dist);
            const float size = std::clamp(b.eta / 0.6f, 0.15f, 2.2f) * b.brk;      // (1: a breaker 60 cm high)
            const float rock = glm::smoothstep(0.30f, 0.9f, b.slope);
            const float up_k = std::sqrt(size) * (1.0f + 1.5f * rock);
            const float fresh = std::exp(-b.t * 2.2f);                              // (the first half second: the lip comes down)
            const glm::vec2 along(-b.up.y, b.up.x);
            const float y = b.lv + b.eta, fl = std::max(b.lv - 0.05f, b.ground);
            auto spot = [&](float w) { return b.q + along * rr(-w, w) + b.up * rr(-0.25f, 0.35f); };
            for (int k = count((26.0f + 110.0f * near_k) * size * (0.6f + 2.2f * fresh), dt); k > 0; --k) {
                if (S.drops.size() >= kMaxDrops) break;
                const glm::vec2 q = spot(1.0f), h = b.up * (c * rr(0.5f, 1.25f) * (1.0f - 0.8f * rock)) + along * rr(-0.8f, 0.8f);
                const bool gobbet = rnd() < 0.22f;
                S.drops.push_back(Drop{ glm::vec3(q.x, y - rr(0.0f, 0.12f), q.y), glm::vec3(h.x, rr(0.6f, gobbet ? 2.4f : 3.4f) * up_k, h.y), 0.0f, rr(0.6f, 1.6f),
                                        gobbet ? rr(0.012f, 0.030f) : rr(0.004f, 0.009f), fl });
            }
            for (int k = count((1.5f + 11.0f * fresh) * std::min(size, 1.6f) * (0.35f + 0.65f * near_k), dt); k > 0; --k) {
                const glm::vec2 q = spot(0.9f), h = b.up * (c * rr(0.55f, 0.95f) * (1.0f - rock));
                crown(glm::vec3(q.x, b.lv + 0.45f * b.eta, q.y), glm::vec3(h.x, 0.0f, h.y), rr(0.7f, 1.5f) * std::sqrt(size), rr(0.40f, 0.85f) * up_k, rr(0.45f, 0.8f));
            }
            for (int k = count((0.20f + 0.75f * wk + 2.2f * fresh + 1.2f * rock) * size, dt); k > 0; --k) {
                if (S.mist.size() >= kMaxMist) break;
                const glm::vec2 q = spot(1.0f), h = wd * (Ws * rr(0.25f, 0.45f)) + b.up * (0.35f * c);
                S.mist.push_back(Mist{ glm::vec3(q.x, y + rr(0.1f, 0.3f) * up_k, q.y), glm::vec3(h.x, rr(0.3f, 0.8f) * up_k, h.y), 0.0f, rr(1.1f, 2.4f), rr(0.45f, 1.1f) * std::sqrt(size), rr(0.05f, 0.12f), rr(0.0f, 100.0f) });
            }
            ++i;
        }
        // A WAVE BURSTS ON A ROCK (2026-12-28, "waves nice with the stone debris?"): they ran past the blocks and stacks as if nothing stood
        // there. Places right before a rock, on the side the sea comes from, where the water has just jumped up: it is thrown up the
        // rock, by the height of the jump, and falls back.
        for (size_t i = 0; i < S.hits.size();) { S.hits[i].z += dt; if (S.hits[i].z > 2.6f) { S.hits[i] = S.hits.back(); S.hits.pop_back(); } else ++i; }
        const bool coast = !no_surf && std::abs(eye.x - 1660.0f) < 180.0f && eye.z > -2480.0f && eye.z < -1320.0f;
        for (int i = 0; coast && i < 110; ++i) {
            const float a = rr(0.0f, 6.2831853f), dd = std::pow(rnd(), 0.65f) * 78.0f;
            const glm::vec2 q = eye2 + glm::vec2(std::cos(a), std::sin(a)) * dd;
            const float gap = rocks.sea_rock_gap(q.x, q.y);
            if (gap < 0.3f || gap > 1.5f) continue;
            const glm::vec2 g(rocks.sea_rock_gap(q.x + 1.0f, q.y) - rocks.sea_rock_gap(q.x - 1.0f, q.y), rocks.sea_rock_gap(q.x, q.y + 1.0f) - rocks.sea_rock_gap(q.x, q.y - 1.0f));
            const float gl = glm::length(g);
            At o;
            if (gl < 0.2f || !look(q, o)) continue;
            const glm::vec2 out = g / gl, along(-out.y, out.x);
            if (glm::dot(out, o.up) > 0.2f) continue;
            const float jump = o.eta - surf_eta(q.x, q.y, o.ground - o.lv, o.slope, eng.anim_time_ - 0.3f, Ws, eng.env_->water_drift, nullptr);
            if (jump < 0.10f) continue;
            bool taken = false;
            for (const glm::vec3& h : S.hits) if (glm::dot(glm::vec2(h) - q, glm::vec2(h) - q) < 1.3f * 1.3f) { taken = true; break; }
            if (taken) continue;
            S.hits.push_back(glm::vec3(q, 0.0f));
            ++S.emitters;
            const float size = std::clamp(jump / 0.35f, 0.35f, 1.8f), up_k = std::sqrt(size), y = o.lv + 0.6f * o.eta;
            const float near_k = 1.0f - glm::smoothstep(20.0f, 70.0f, glm::distance(glm::vec3(q.x, y, q.y), eye));
            const auto spot = [&](float w) { return q + along * rr(-w, w) - out * (gap * rr(0.1f, 0.8f)); };
            for (int k = int((35.0f + 105.0f * near_k) * size); k > 0 && S.drops.size() < kMaxDrops; --k) {
                const glm::vec2 p = spot(1.0f), h = out * rr(-0.4f, 1.5f) + along * rr(-1.2f, 1.2f);
                const float lift = rnd();                              // (most of it low, a little of it high)
                S.drops.push_back(Drop{ glm::vec3(p.x, y + rr(0.0f, 0.3f), p.y), glm::vec3(h.x, (1.2f + 4.6f * lift * lift) * up_k, h.y), 0.0f, rr(0.8f, 1.9f),
                                        rnd() < 0.25f ? rr(0.012f, 0.032f) : rr(0.004f, 0.010f), std::max(o.lv - 0.05f, o.ground) });
            }
            for (int k = 3 + int(3.0f * size); k > 0; --k) {
                const glm::vec2 p = spot(1.1f);
                crown(glm::vec3(p.x, o.lv + 0.3f * o.eta, p.y), glm::vec3(out.x * 0.4f, rr(0.2f, 0.9f) * up_k, out.y * 0.4f), rr(1.0f, 2.2f) * up_k, rr(0.8f, 2.1f) * up_k, rr(0.55f, 1.05f));
            }
            for (int k = count(2.0f * size, 1.0f); k > 0 && S.mist.size() < kMaxMist; --k) {
                const glm::vec2 p = spot(0.8f), h = wd * (Ws * rr(0.15f, 0.35f));
                S.mist.push_back(Mist{ glm::vec3(p.x, y + rr(0.3f, 0.9f) * up_k, p.y), glm::vec3(h.x, rr(0.5f, 1.3f) * up_k, h.y), 0.0f, rr(1.2f, 2.6f), rr(0.5f, 1.1f) * up_k, rr(0.06f, 0.14f), rr(0.0f, 100.0f) });
            }
        }
    } else { S.breakers.clear(); S.hits.clear(); }
    for (size_t i = 0; i < S.crowns.size();) {
        Crown& c = S.crowns[i];
        c.t += dt; c.p += c.v * dt; c.v *= 1.0f - std::min(1.6f * dt, 0.5f);
        if (c.t > c.life) { S.crowns[i] = S.crowns.back(); S.crowns.pop_back(); } else ++i;
    }
    // ---- the droplets fly and fall (air drag as the splashes' droplets: water_fx.cpp)
    CPU_SCOPE("+sp-drops");
    const glm::vec3 air = [&] { const glm::vec4 w = eng.env_->water_wind; return glm::vec3(w.x, 0.0f, w.y) * (0.5f * w.z); }();      // (they are dragged along by the wind near the water)
    for (size_t i = 0; i < S.drops.size();) {
        Drop& d = S.drops[i];
        d.t += dt;
        const float v = glm::length(d.v - air);
        d.v.y -= 9.81f * dt;
        d.v = air + (d.v - air) / (1.0f + (0.0035f / std::max(d.size, 0.002f)) * v * dt);
        d.p += d.v * dt;
        bool dead = d.t > d.life || glm::distance(d.p, eye) > kReach + 20.0f;
        if (!dead && d.v.y < 0.0f && d.p.y <= d.floor) dead = true;
        if (dead) { S.drops[i] = S.drops.back(); S.drops.pop_back(); } else ++i;
    }
    for (size_t i = 0; i < S.mist.size();) {
        Mist& m = S.mist[i];
        m.t += dt;
        m.p += m.v * dt;
        m.v *= 1.0f - 0.6f * dt;
        if (m.t > m.life || glm::distance(m.p, eye) > kReach + 30.0f) { S.mist[i] = S.mist.back(); S.mist.pop_back(); } else ++i;
    }
    if (lg && (S.log_t -= dt) <= 0.0f) {
        S.log_t = 1.0f;
        log::infof("[spray] %d emitters (%zu breakers, %zu bursts on rocks), %zu droplets, %zu mist puffs, %zu crowns", S.emitters, S.breakers.size(), S.hits.size(), S.drops.size(), S.mist.size(), S.crowns.size());
    }
}

// The vertices for render_fx: droplets as short streaks (kind 4), mist as soft sheets (kind 8:
// tint = alpha, brightness, seed).
void WaterSys::water_spray_fx(std::vector<Vertex>& drops, std::vector<Vertex>& mist, glm::vec3 eye, glm::vec3 R, glm::vec3 U) {
    const Spray& S = g_sp;
    const float px_ang = 1.678f / std::max(1.0f, float(eng.render_extent_.height));
    for (const Drop& d : S.drops) {
        const float dist = glm::distance(d.p, eye);
        const float sp = glm::length(d.v);
        const glm::vec3 dir = sp > 1e-3f ? d.v / sp : glm::vec3(0.0f, -1.0f, 0.0f);
        const float len = std::max(d.size * 2.2f, sp * 0.016f);
        const float w = std::max(d.size, dist * px_ang * 0.75f);
        float a = glm::clamp(d.size / w, 0.12f, 1.0f) * glm::clamp((d.life - d.t) * 3.0f, 0.0f, 1.0f) * std::min(1.0f, d.t * 20.0f + 0.3f);
        const glm::vec3 p0 = d.p - dir * len, p1 = d.p;
        glm::vec3 s0 = glm::cross(p1 - p0, eye - p0);
        const float l = glm::length(s0);
        s0 = l > 1e-6f ? s0 / l : U;
        const glm::vec3 a0 = s0 * (w * 0.6f), a1 = s0 * w;
        const Vertex q0{ p0 - a0, glm::vec3(1.0f), { a * 0.35f, -1.0f } }, q1{ p0 + a0, glm::vec3(1.0f), { a * 0.35f, 1.0f } };
        const Vertex q2{ p1 + a1, glm::vec3(1.0f), { a, 1.0f } }, q3{ p1 - a1, glm::vec3(1.0f), { a, -1.0f } };
        drops.insert(drops.end(), { q0, q1, q2, q0, q2, q3 });
    }
    for (const Mist& m : S.mist) {
        const float k = m.t / m.life;
        const float r = m.r * (1.0f + 0.8f * k);
        const float a = m.a * glm::smoothstep(0.0f, 0.15f, k) * (1.0f - glm::smoothstep(0.3f, 1.0f, k));
        const glm::vec3 Rr = R * r, Uu = U * r;
        const glm::vec3 tint(a, 1.0f, m.seed);
        const Vertex q0{ m.p - Rr - Uu, tint, { -1.0f, -1.0f } }, q1{ m.p + Rr - Uu, tint, { 1.0f, -1.0f } };
        const Vertex q2{ m.p + Rr + Uu, tint, { 1.0f, 1.0f } }, q3{ m.p - Rr + Uu, tint, { -1.0f, 1.0f } };
        mist.insert(mist.end(), { q0, q1, q2, q0, q2, q3 });
    }
}

// THE WATERFALLS (2026-11-29, rebuilt - the owner: "the waterfalls look ugly and artifacty, reimplement it").
// Before: the stream's height field stood in for the falling water - a steep face that can be seen only from
// downstream (from behind the lip the eye looked under it), with blended strips laid over it. Now each fall of
// the stream (a step of 1.2 m or more) is a SHEET OF WATER in its own right, as the reference's falls are a
// body mesh: across the water's whole wet width, each column leaves its lip at v0 = 2 m/s and falls as thrown
// water does (x = v0 t, y = -g t^2 / 2) to 35 cm under the pool's surface; it starts 0.7 m upstream of the
// lip lying on the water (rolling over the edge: no seam where the stream's surface ends). The lip is found
// per column on the course's own surface (wc::stream_surface: the horseshoe, the wander) - where it begins to
// drop. Worked out once per fall (the stream does not move). The water's own steep face stays under it.
// fx_ribbon.frag kind 14 with tint = (seconds since the lip - 0 on the roll-over, metres across, 3 + 0.9 x
// the flow's angle / 2 pi), uv = (0..1 across, -0.3 .. 0 on the roll-over, 0..1 down the fall): the shader
// takes the sheet's normal from the throw's own curve (smooth, not the triangles'), lays the strands in the
// time since the lip, and draws it solid - white where the water is torn to air, glassy green just over the
// lip. The splash crowns (kind 14, tint.z = 2) stand along the line where it meets the pool.
// VIBE_NO_CURTAIN=1: none.
void WaterSys::water_fall_curtains(std::vector<Vertex>& out, glm::vec3 eye) {
    // (the breaking waves' crowns first: a splash is the same sheet at a fall's foot and on a crest)
    for (const Crown& c : g_sp.crowns) {
        glm::vec3 rgt(eye.z - c.p.z, 0.0f, c.p.x - eye.x);
        const float rl = glm::length(rgt);
        rgt = rl > 1e-4f ? rgt / rl : glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::vec3 R = rgt * c.w, U = glm::vec3(0.0f, c.h, 0.0f) + c.v * (0.10f * c.h), tint(c.t / c.life, c.seed, 2.3f);
        const Vertex q0{ c.p - R, tint, { -1.0f, 0.0f } }, q1{ c.p + R, tint, { 1.0f, 0.0f } };
        const Vertex q2{ c.p + R + U, tint, { 1.0f, 1.0f } }, q3{ c.p - R + U, tint, { -1.0f, 1.0f } };
        out.insert(out.end(), { q0, q1, q2, q0, q2, q3 });
    }
    static const bool off = std::getenv("VIBE_NO_CURTAIN") != nullptr;
    if (off || !globe::current().home) return;
    struct Curtain { glm::vec2 mid, lip{ 0.0f }, dir{ 0.0f }; std::vector<Vertex> v; std::vector<size_t> rows; std::vector<glm::vec3> foot; float drop = 0.0f; };
    static std::vector<Curtain> cur;
    static float made_wl = -1e9f;
    const wc::Course& st = wc::stream(eng.rt_.water_level);
    if (!st.ok) return;
    if (made_wl != eng.rt_.water_level) {
        made_wl = eng.rt_.water_level;
        cur.clear();
        constexpr int NO = 8;      // rows of the roll-over
        constexpr float g = wc::sheet::gravity;
        for (size_t k = 1; k + 1 < st.pts.size(); ++k) {
            if (!wc::joined(st, int(k) - 1)) continue;
            const glm::vec4 A = st.pts[k - 1], B = st.pts[k];
            const float drop = A.z - B.z;
            if (B.w >= 0.0f || drop < wc::sheet::min_drop) continue;
            // (2026-12-22: every step, not only the falls over 1.2 m - a small step was the stream's own surface folded down
            //  a steep face, seen as glass shards and pale plates from downstream)
            const bool low_step = drop < wc::sheet::big_drop;
            const int NR = low_step ? 8 : 16;
            const float v0 = wc::sheet::speed_of(drop) * (std::abs(B.w) > 7.0f ? 1.35f : 1.0f), back_k = low_step ? 0.45f : 1.0f;
            const glm::vec2 a(A.x, A.y), b(B.x, B.y);
            const float L = std::max(glm::distance(a, b), 0.1f);
            const glm::vec2 dir = (b - a) / L, side(-dir.y, dir.x);
            const bool river = std::abs(B.w) > 7.0f;
            // A RIVER'S FALL (2026-12-24, second round) is no one curtain: its lip wanders, rock stands in it, and part of it is a
            // chute, which is the water's own surface. A sheet for each stretch that plunges, with water on it.
            std::vector<glm::vec2> parts;      // (middle, half width)
            if (river) {
                const float R = std::abs(B.w) * 1.15f + 0.8f;
                float from = 0.0f; bool in = false;
                for (float q = -R; q <= R + 0.6f; q += 0.5f) {
                    float al = 0.0f, fl = 0.0f; wc::lip_at(st, int(k) - 1, q, al, fl);
                    const glm::vec2 p = a + dir * (al - 0.2f) + side * q;
                    const bool plunge = q <= R && fl < 2.6f && world_ground_height(p.x, p.y, eng.rt_.water_level, 9) < A.z - 0.12f;
                    if (plunge && !in) { in = true; from = q; }
                    if (!plunge && in) { in = false; if (q - from > 1.6f) parts.push_back({ 0.5f * (from + q - 0.5f), 0.5f * (q - 0.5f - from) }); }
                }
            } else {
                // (as far as the water goes on either hand, 2026-12-31: a wide pool's edge ran past the sheet's sides, and the bare steep face stood beside it)
                const float R = std::abs(B.w) * 1.15f + 0.8f;
                float side_r[2] = { R, R };
                for (int s = 0; s < 2; ++s)
                    for (float q = R; q < 2.0f * R; q += 0.25f) {
                        float al = 0.0f, fl = 0.0f; const float lat = s ? q : -q; wc::lip_at(st, int(k) - 1, lat, al, fl);
                        const glm::vec2 p = a + dir * (al - 0.1f) + side * lat;
                        const float y = wc::stream_surface(p, eng.rt_.water_level);
                        if (y < B.z + 0.5f * drop || world_ground_height(p.x, p.y, eng.rt_.water_level, 9) > y + 0.35f) break;      // (into the bank a little: the ground hides it)
                        side_r[s] = q + 0.25f;
                    }
                parts.push_back({ 0.5f * (side_r[1] - side_r[0]), 0.5f * (side_r[0] + side_r[1]) });
            }
            for (const glm::vec2& part : parts) {
            const int NC = river ? std::clamp(int(part.y * 2.0f / 0.7f) + 2, 6, 40) : 40;      // (columns across)
            const float mid = part.x, hw = part.y;      // (a brook's: out to the banks: beside it the steep surface stood bare; where there is no water there is no column)
            float ang = std::atan2(dir.y, dir.x) / 6.2831853f;
            ang -= std::floor(ang);
            const float tz = (low_step ? 4.0f : 3.0f) + 0.9f * ang;
            Curtain C; C.mid = river ? a + dir * (0.5f * L) + side * mid : b; C.drop = drop; C.dir = dir;
            // each column: its lip (where the surface begins to drop) and its points
            struct Col { bool ok = false, interp = false; glm::vec3 lip{ 0.0f }; std::vector<glm::vec3> p; std::vector<float> t, v; };
            std::vector<Col> col(static_cast<size_t>(NC));
            std::vector<float> slip(static_cast<size_t>(NC), -1.0f);
            auto lat_of = [&](int ci) { return mid + (float(ci) / float(NC - 1) * 2.0f - 1.0f) * hw; };
            // (the surface with its relief - the humps by the stones - as it is drawn: the sheet must lie over it)
            auto at_l = [&](float s, float lat) { const glm::vec2 p = a + dir * s + side * lat; float y = wc::stream_surface(p, eng.rt_.water_level); if (y > -1e8f) y = std::max(y, water_surface_y(p.x, p.y)); return glm::vec3(p.x, y, p.y); };
            // (the water's level where it goes over, its notches with it: water_course.cpp lip_dip)
            auto top_of = [&](int ci) { return A.z - wc::lip_sag(st, int(k) - 1, lat_of(ci)); };
            // 1. each column's lip: the last point at the pool's level above before the surface drops (gaps in the
            //    water - a stone in it - are stepped over, not taken for its end)
            for (int ci = 0; ci < NC; ++ci) {
                Col& c = col[size_t(ci)];
                bool any = false; glm::vec3 prev(0.0f);
                const float top = top_of(ci);
                float s0 = 0.2f * L, s1 = L + 2.5f;
                if (river) { float al = 0.0f, fl = 0.0f; wc::lip_at(st, int(k) - 1, lat_of(ci), al, fl); s0 = al - 1.5f; s1 = al + fl + 1.0f; }
                for (float s = s0; s < s1; s += 0.05f) {
                    const glm::vec3 q = at_l(s, lat_of(ci));
                    if (q.y < -1e8f) continue;
                    if (any && q.y < top - (river ? 0.12f : 0.05f)) { slip[size_t(ci)] = s - 0.05f; c.lip = prev; c.ok = true; break; }
                    if (q.y >= top - (river ? 0.12f : 0.05f)) { any = true; prev = q; }
                }
            }
            if (std::getenv("VIBE_LOG_SPRAY")) {
                int n0 = 0; for (const Col& c : col) n0 += c.ok;
                log::infof("[spray] sheet of step %zu: %.1f .. %.1f m across (the channel's half width %.1f), %d of %d columns on the water", k - 1, double(mid - hw), double(mid + hw), double(std::abs(B.w)), n0, NC);
            }
            // 2. a column without one between two with one (a stone on the lip): its lip between theirs - a hole in the
            //    sheet showed the water's glassy face through it
            for (int ci = 1; ci + 1 < NC; ++ci) {
                if (col[size_t(ci)].ok) continue;
                int l = ci - 1, r = ci + 1;
                while (l >= 0 && !col[size_t(l)].ok) --l;
                while (r < NC && !col[size_t(r)].ok) ++r;
                if (l < 0 || r >= NC) continue;
                const float f = float(ci - l) / float(r - l);
                col[size_t(ci)].lip = glm::mix(col[size_t(l)].lip, col[size_t(r)].lip, f);
                slip[size_t(ci)] = glm::mix(slip[size_t(l)], slip[size_t(r)], f);
                col[size_t(ci)].ok = true; col[size_t(ci)].interp = true;
            }
            // The course blends neighboring reaches. The first 5 cm dip
            // can be several metres before the actual drop. Sweep forward
            // from it, then protect the triangles between adjacent columns.
            const float dx = hw * 2.f / float(NC - 1);
            for (int i = 0; i < NC; ++i) {
                if (!col[i].ok) continue;
                const float lat = lat_of(i);
                slip[i] = wc::sheet::launch(slip[i], L + 1.25f, top_of(i) + .08f, B.z, [&](float x) {
                    return wc::stream_surface(a + dir*x + side*lat, eng.rt_.water_level);
                }, v0);
            }
            const auto launch = slip;
            for (int i = 0; i < NC; ++i) {
                if (!col[i].ok) continue;
                // Limit the lateral slope without bringing the launch back
                // behind the ledge. Retain the natural bend of the crest.
                for (int j = 0; j < NC; ++j)
                    slip[i] = std::max(slip[i], launch[j] - (river ? 2.4f : 1.05f) * dx * float(std::abs(i-j)));
                slip[i] = .5f * slip[i] + .5f * std::max({slip[i], launch[std::max(i-1,0)], launch[std::min(i+1,NC-1)]});
                if (river) slip[i] += 0.30f;      // (clear of the water's own face behind it: the two crossed in rings)
                const auto p = a + dir*slip[i] + side*lat_of(i);
                col[i].lip = {p.x, top_of(i), p.y};
            }
            // 3. the points: the roll-over on the water, then the throw
            for (int ci = 0; ci < NC; ++ci) {
                Col& c = col[size_t(ci)];
                if (!c.ok) continue;
                const glm::vec3 lip = c.lip;
                const float s_lip = slip[size_t(ci)];
                for (int r = 0; r < NO; ++r) {
                    // (2026-11-29, the owner: the fast water "2 metres earlier, with a fade" - it began 0.7 m before the lip)
                    //  (then: "blend in more gradually" - from 3 m, faded in over 2.4 m)
                    constexpr float backs[NO] = { 3.0f, 2.4f, 1.8f, 1.3f, 0.9f, 0.6f, 0.3f, 0.1f };
                    const float back = backs[r] * back_k;
                    // (straight back from the lip where it was interpolated over a stone - the surface there is the stone's gap -
                    //  and never more than 10 cm over the lip: a long roll-over drew a stretched glassy band)
                    glm::vec3 q = c.interp ? glm::vec3(-1e9f) : at_l(s_lip - back, lat_of(ci));
                    const bool off_water = !c.interp && q.y < -1e8f;      // (the stream narrower up there: over the bank, faded out)
                    if (q.y < -1e8f) { q = lip - glm::vec3(dir.x, 0.0f, dir.y) * back; }
                    q.y = glm::clamp(q.y, lip.y, std::min(lip.y + 0.1f + 0.35f * back, A.z + 0.1f + 0.05f * back)) + 0.08f;      // (8 cm over the water: at 2.5 cm the stream's relief rose over it in patches and the clear water - seen steeply from above - showed the rock under the lip, 2026-11-29)
                    // (v = -0.1 per metre back: the shader fades it in from 3 m to 0.6 m before the lip)
                    c.p.push_back(q); c.t.push_back(-back / 1.5f); c.v.push_back(off_water ? -0.3f : -0.1f * backs[r]);      // (t < 0: before the lip, running at 1.5 m/s - the strands stream over the bend)
                }
                const float T = std::sqrt(2.0f * std::max(lip.y - (B.z - 0.35f), 0.2f) / g);
                for (int r = 0; r < NR; ++r) {
                    const float f = float(r) / float(NR - 1), t = T * f;
                    const glm::vec2 h = glm::vec2(lip.x, lip.z) + dir * (v0 * t + 0.04f);
                    c.p.push_back(glm::vec3(h.x, lip.y + 0.08f - 0.5f * g * t * t, h.y)); c.t.push_back(t); c.v.push_back(f);
                }
                // (where it meets the pool: the splash crowns' line)
                const float tf = wc::sheet::flight_time(lip.y + .08f - B.z);
                const glm::vec2 fh = glm::vec2(lip.x, lip.z) + dir * (v0 * tf + 0.04f);
                C.foot.push_back(glm::vec3(fh.x, B.z, fh.y));
            }
            int first = 0, last = NC - 1;      // (the sheet's own sides: where it has water)
            while (first < NC - 1 && !col[size_t(first)].ok) ++first;
            while (last > first && !col[size_t(last)].ok) --last;
            // (a stone in the edge parts the sheet: below it a gap as wide as the stone, closing on the way down. rock_formations.cpp)
            std::vector<glm::vec2> split;      // (m across, half the gap)
            if (!low_step) {
                std::vector<glm::vec4> obs;
                water_bed_obstacles(C.mid, hw + 4.0f, obs);
                for (const glm::vec4& o : obs) {
                    const glm::vec2 q = glm::vec2(o) - a;
                    const float lat = glm::dot(q, side), on = glm::dot(q, dir), i = (lat - mid + hw) / dx;
                    if (i < 0.0f || i > float(NC - 1) || !col[size_t(i)].ok || o.w < col[size_t(i)].lip.y + 0.05f) continue;
                    if (const float s = slip[size_t(i)]; on > s - 1.3f && on < s + 0.6f) split.push_back({ lat, 0.22f * o.z });      // (the sheet thins out over a metre beside it as well: fall_edge)
                }
            }
            auto u_of = [&](int ci, float f) {      // (metres to the sheet's nearer side; f: 0 at the edge, 1 at the foot)
                float u = dx * float(std::min(ci - first, last - ci));
                for (const glm::vec2& s : split) u = std::min(u, std::abs(lat_of(ci) - s.x) - s.y * (1.0f - 0.85f * f));
                return u;
            };
            // (row by row, from the bend down: drawn back to front - see below - as nothing here writes depth)
            const int nr = NO + NR;
            for (int r = 0; r + 1 < nr; ++r) {
                C.rows.push_back(C.v.size());
                for (int ci = 0; ci + 1 < NC; ++ci) {
                    const Col &c0 = col[size_t(ci)], &c1 = col[size_t(ci) + 1];
                    if (!c0.ok || !c1.ok) continue;
                    const float l0 = lat_of(ci), l1 = lat_of(ci + 1);
                    auto V = [&](int i, const Col& c, int rr, float lat) {
                        return Vertex{ c.p[size_t(rr)], glm::vec3(c.t[size_t(rr)], lat, tz), { u_of(i, std::max(c.v[size_t(rr)], 0.0f)), c.v[size_t(rr)] } };
                    };
                    const Vertex q0 = V(ci, c0, r, l0), q1 = V(ci + 1, c1, r, l1), q2 = V(ci + 1, c1, r + 1, l1), q3 = V(ci, c0, r + 1, l0);
                    C.v.insert(C.v.end(), { q0, q1, q2, q0, q2, q3 });
                }
            }
            // The turbulent pool extends along the curved line where water
            // lands. Cache its mesh with the sheet. No ground queries in draw.
            if (C.foot.size() >= 2) {
                const int bands = low_step ? 5 : 10;      // (the ribbons' vertices are one buffer for every effect: a small step takes 4700)
                const int width = int(C.foot.size());
                const float reach = low_step ? .55f + 1.1f * drop : std::clamp(1.16f + .90f * drop, 1.65f, 4.65f);
                const float heap = .365f * std::min(1.f, drop / 1.5f);
                std::vector<Vertex> strip(size_t(width) * (bands+1));
                for (int i=0; i<width; ++i) {
                    const auto foot = C.foot[i];
                    const float u = float(i) / float(width-1);
                    for (int r=0; r<=bands; ++r) {
                        const float v = float(r) / float(bands);
                        const float d = v * reach - .26f;
                        const glm::vec2 p = glm::vec2(foot.x,foot.z) + d*dir;
                        const float swell = std::exp(-10.f*(v-.37f)*(v-.37f));
                        // Pool waves from the GPU solver can crest above the
                        // still-water level. Leave clearance across the boil,
                        // then settle back onto the local pool at the tail.
                        const float y = std::clamp(water_surface_y(p.x,p.y),B.z-.08f,B.z+.48f);
                        strip[r*width+i] = Vertex{ {p.x,y+.045f+heap*swell,p.y}, {d,u*hw*2.f,1.f}, {u,v} };
                    }
                }
                for (int r=0; r<bands; ++r) {
                    C.rows.push_back(C.v.size());
                    for (int i=0; i<width-1; ++i) {
                        const auto* v = strip.data()+r*width+i;
                        C.v.insert(C.v.end(), {v[0],v[1],v[width+1],v[0],v[width+1],v[width]});
                    }
                }
            }
            {
                int n = 0;
                for (const Col& c : col) if (c.ok) { C.lip += glm::vec2(c.lip.x, c.lip.z); ++n; }
                if (n > 0) C.lip /= float(n);
            }
            if (!C.v.empty()) cur.push_back(std::move(C));
            }
        }
        log::infof("[spray] waterfall sheets: %zu", cur.size());
    }
    // THE SPLASH where the curtain meets the pool (the reference: splash sheets at the foot of its falls): crowns
    // of white water thrown up along the foot line, each a soft sheet turned to the eye that bursts up and
    // falls back in under a second. Stateless - slot s along the foot runs its own cycle (period and phase
    // from a hash), and each cycle lands at its own place - so nothing is ticked or stored. Drawn by kind 14
    // with tint = (age 0..1, seed, 2), uv = (-1..1 across, 0..1 up).
    auto hsh = [](uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return float(x >> 8) * (1.0f / 16777216.0f); };
    const float now = float(std::fmod(double(eng.anim_time_), 3600.0));
    for (size_t ci = 0; ci < cur.size(); ++ci) {
        const Curtain& C = cur[ci];
        if (glm::distance(C.mid, glm::vec2(eye.x, eye.z)) >= (C.drop < wc::sheet::big_drop ? 60.0f : 160.0f)) continue;
        // (nothing here writes depth - the pass reads the scene's depth as it draws - so what is drawn later lies
        //  over what was drawn before. Seen from above the lip the crowns at the foot are BEHIND the sheet: drawn
        //  after it, they lay white sky-lit patches over the top of the fall, 2026-11-29. So the sheet goes after
        //  them from upstream (the eye before the middle of the throw), before them from downstream.
        //  The sheet's own rows likewise: from upstream the falling part is behind the bend - drawn after it, it
        //  covered the bend and only the fall's back was seen - so there the rows go from the bottom up.)
        const bool eye_up = glm::dot(glm::vec2(eye.x, eye.z) - C.lip, C.dir) < 0.8f;
        const size_t sheet_at = out.size();
        if (eye_up) {
            for (size_t r = C.rows.size(); r-- > 0;)
                out.insert(out.end(), C.v.begin() + std::ptrdiff_t(C.rows[r]), r + 1 < C.rows.size() ? C.v.begin() + std::ptrdiff_t(C.rows[r + 1]) : C.v.end());
        } else {
            out.insert(out.end(), C.v.begin(), C.v.end());
        }
        if (C.foot.size() < 2 || glm::distance(C.mid, glm::vec2(eye.x, eye.z)) > (C.drop < wc::sheet::big_drop ? 35.0f : 70.0f)) continue;
        const size_t crowns_at = out.size();
        const float hgt = 0.55f * std::sqrt(std::min(C.drop, 4.0f));
        const int ns = std::min(int(C.foot.size() - 1) * (C.drop < wc::sheet::big_drop ? 1 : 2), 72);
        for (int s = 0; s < ns; ++s) {
            const uint32_t key = uint32_t(ci) * 7919u + uint32_t(s) * 104729u;
            const float per = 0.65f + 0.45f * hsh(key);
            const float ph = now / per + hsh(key + 1u);
            const float age = ph - std::floor(ph);
            const uint32_t cyc = uint32_t(int64_t(std::floor(ph)) & 0xFFFFF);
            const float f = (float(s) + hsh(key ^ (cyc * 2654435761u))) / float(ns) * float(C.foot.size() - 1);
            const size_t i0 = std::min(size_t(f), C.foot.size() - 2);
            glm::vec3 p = glm::mix(C.foot[i0], C.foot[i0 + 1], f - float(i0));
            const glm::vec3 acr = C.foot[i0 + 1] - C.foot[i0];
            const glm::vec3 dn = glm::normalize(glm::vec3(acr.z, 0.0f, -acr.x) + glm::vec3(1e-5f));
            // (out into the pool a little, either side of the sheet's line; down to the surface)
            const float off = (hsh(key ^ (cyc * 40503u)) - 0.3f) * 0.6f;
            p += dn * off; p.y -= 0.06f;
            const float w = (0.35f + 0.35f * hsh(key ^ (cyc * 9176u))) * (0.8f + 0.2f * hgt);
            const float h = hgt * (0.6f + 0.6f * hsh(key ^ (cyc * 31337u)));
            glm::vec3 rgt = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), eye - p);
            rgt.y = 0.0f;
            const float rl = glm::length(rgt);
            rgt = rl > 1e-4f ? rgt / rl : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 R = rgt * w, U(0.0f, h, 0.0f);
            const glm::vec3 tint(age, hsh(key ^ cyc) * 50.0f, 2.0f);
            const Vertex q0{ p - R, tint, { -1.0f, 0.0f } }, q1{ p + R, tint, { 1.0f, 0.0f } };
            const Vertex q2{ p + R + U, tint, { 1.0f, 1.0f } }, q3{ p - R + U, tint, { -1.0f, 1.0f } };
            out.insert(out.end(), { q0, q1, q2, q0, q2, q3 });
        }
        if (eye_up) std::rotate(out.begin() + std::ptrdiff_t(sheet_at), out.begin() + std::ptrdiff_t(crowns_at), out.end());      // (the crowns first)
    }
}

}  // namespace vibe
