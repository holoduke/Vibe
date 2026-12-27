// THE HIKERS' CAMPFIRES (2026-12-26; engine/camps.h, docs/systems/terrain.md "Walking trails"): flames, a thin smoke, sparks, the
// light on what stands round it and the crackle. High in the evening, low by day. It is a small tame fire of its own and not one of
// gpup::add_fire's: those are wrecks and craters, which the fire brigade comes out for. Only the camps within kSeen are lit at all.
//   VIBE_LOG_CAMP=1      once a second: the nearest camp, how far, how high it burns
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/camps.h"
#include "engine/fire_light.h"
#include "engine/globe.h"
#include "engine/gpu_particles.h"
#include "engine/log.h"
#include "engine/sound_space.h"
#include "engine/world_sound.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <vector>

namespace vibe {
namespace {
constexpr float kSeen = 260.0f;
constexpr sound_space::Shape kShape{ 2.2f, 9000.0f, 90.0f };
struct Fire { glm::vec3 at{0.0f}; double t = 0.0; float flame = 0, smoke = 0, spark = 0, high = 0; bool near_ = false; uint32_t seed = 1; };
std::vector<Fire> g_fires;
uint32_t g_src = 0; int g_clip = 0, g_heard = -1;
}  // namespace

void TownLifeSys::camp_fires_tick(float dt) {
    if (dt <= 0.0f || !globe::current().home) { for (Fire& f : g_fires) f.near_ = false; return; }
    const auto& all = camps::home();
    if (g_fires.size() != all.size()) {
        g_fires.assign(all.size(), {});
        for (size_t i = 0; i < all.size(); ++i) { g_fires[i].at = { all[i].x, -1e6f, all[i].z }; g_fires[i].seed = 7919u * uint32_t(i + 3); g_fires[i].t = 13.7 * double(i); }
    }
    const glm::vec3 eye = eng.sys<CarCrashSys>().cam_eye();
    const float night = eng.env_ && eng.env_->night >= 0.0f ? eng.env_->night : 0.0f, wet = eng.env_ ? glm::clamp(eng.env_->rain, 0.0f, 1.0f) : 0.0f;
    int best = -1; float bd = 1e9f;
    for (size_t i = 0; i < g_fires.size(); ++i) {
        Fire& f = g_fires[i];
        const float d = glm::distance(glm::vec2(eye.x, eye.z), glm::vec2(f.at.x, f.at.z));
        f.near_ = d < kSeen;
        if (!f.near_) continue;
        if (d < bd) { bd = d; best = int(i); }
        f.at.y = eng.sys<CarGroundSys>().people_ground(f.at.x, f.at.z);
        f.t += dt;
        f.high = (0.55f + 0.45f * night) * (1.0f - 0.6f * wet);
        const float k = f.high * fire_light::fuel(f.t, f.seed);
        if (!gpup::on()) continue;
        if (const uint32_t n = gpup::take_rate(f.flame, 58.0f * k, dt)) {
            gpup::Burst b; b.kind = gpup::Flame; b.count = n;
            b.pos = f.at + glm::vec3(0.0f, 0.16f, 0.0f); b.pos_jit = glm::vec3(0.17f, 0.06f, 0.17f);
            b.vel = glm::vec3(0.0f, 0.55f + 0.35f * k, 0.0f); b.vel_jit = 0.16f;
            b.size = 0.145f; b.size_jit = 0.4f; b.life = 0.43f; b.life_jit = 0.35f;
            b.color = glm::vec3(1.0f, 0.55f, 0.2f); b.opacity = 0.75f; b.floor_y = f.at.y;
            gpup::emit(b);
        }
        if (const uint32_t n = gpup::take_rate(f.smoke, d < 120.0f ? 11.0f : 5.0f, dt)) {
            gpup::Burst b; b.kind = gpup::Smoke; b.count = n; b.hot = false;
            b.pos = f.at + glm::vec3(0.0f, 0.85f, 0.0f); b.pos_jit = glm::vec3(0.10f, 0.05f, 0.10f);
            b.vel = glm::vec3(0.0f, 1.25f, 0.0f); b.vel_jit = 0.12f;
            b.size = 0.15f; b.size_jit = 0.35f; b.life = 6.0f; b.life_jit = 0.3f;
            b.color = glm::vec3(0.46f, 0.47f, 0.49f); b.opacity = 0.055f + 0.06f * wet; b.floor_y = f.at.y;
            gpup::emit(b);
        }
        if (const uint32_t n = d < 90.0f ? gpup::take_rate(f.spark, 2.6f * k, dt) : 0u) {
            gpup::Burst b; b.kind = gpup::Spark; b.count = n; b.hot = true;
            b.pos = f.at + glm::vec3(0.0f, 0.35f, 0.0f); b.pos_jit = glm::vec3(0.12f, 0.08f, 0.12f);
            b.vel = glm::vec3(0.0f, 2.1f, 0.0f); b.vel_jit = 0.8f;
            b.size = 0.005f; b.life = 0.9f; b.life_jit = 0.5f;
            b.color = glm::vec3(1.0f, 0.5f, 0.15f); b.opacity = 0.4f; b.floor_y = f.at.y;
            gpup::emit(b);
        }
    }
    // the crackle, of the nearest
    if (eng.audio_ && eng.world_sound_) {
        const bool want = best >= 0 && bd < kShape.hear_m;
        if (g_src && (!want || g_heard != best)) { eng.world_sound_->source_stop(g_src); g_src = 0; }
        if (want && g_clip == 0) {
            const char* path = "assets/sounds/campfire_loop.wav";
            std::error_code ec;
            g_clip = std::filesystem::exists(path, ec) ? 1 : -1;
            if (g_clip > 0) eng.audio_->load_clip(ClipID::Campfire, path); else log::warnf("[camp] %s missing: the fires are silent", path);
        }
        if (want && g_clip > 0) {
            if (!g_src) { g_src = eng.world_sound_->source_start(ClipID::Campfire, kShape, true, 0.0f); g_heard = best; }
            if (g_src) eng.world_sound_->source_update(g_src, g_fires[size_t(best)].at + glm::vec3(0.0f, 0.3f, 0.0f), glm::vec3(0.0f), 0.55f + 0.35f * g_fires[size_t(best)].high, 1.0f);
        }
    }
    static const bool lg = std::getenv("VIBE_LOG_CAMP") != nullptr;      // VIBE_LOG_CAMP=1: the nearest camp once a second (places/camp_fire.cpp)
    static float log_t = 0.0f;
    if (lg && best >= 0 && (log_t -= dt) <= 0.0f) { log_t = 1.0f; log::infof("[camp] %d, %.0f m off at (%.1f, %.2f, %.1f), burns %.2f", best, double(bd), double(g_fires[size_t(best)].at.x), double(g_fires[size_t(best)].at.y), double(g_fires[size_t(best)].at.z), double(g_fires[size_t(best)].high)); }
}

void TownLifeSys::camp_fire_lights(std::vector<glm::vec4>& out) const {
    const float night = eng.env_ && eng.env_->night >= 0.0f ? eng.env_->night : 0.0f;
    const bool listed = light_port_pick_on(eng.rt_.lp_lamp_pick);
    for (const Fire& f : g_fires) {
        if (!f.near_ || f.high < 0.05f) continue;
        fire_light::Light l = fire_light::sample(f.t, f.seed, 0.42f * f.high, night);
        const glm::vec3 at = f.at + glm::vec3(0.0f, 0.62f, 0.0f) + l.offset * 0.35f;      // (over its stones: the logs round it are lit, not only their tops)
        if (listed) {
            LightIn in;
            in.pos = at; in.col = l.colour; in.reach = std::max(l.reach, 13.0f); in.size = 0.16f; in.falloff = -3.6f; in.flags = kVlShadow | kVlFire;
            light_list_add(in);
        } else { out.emplace_back(at, l.reach); out.emplace_back(l.colour * .5f, 0.f); }
    }
}
}  // namespace vibe
