// FIREFLIES in the woods and along the river on warm evenings (2026-12-27; the rules: engine/fireflies.h, docs/systems/terrain.md
// "Fireflies"). Nothing is stored or streamed: the squares round the eye are asked whether their firefly begins to glow in this frame,
// and only then the land there is looked at and one GPU particle sent off.
//   VIBE_NO_FIREFLIES=1      none
//   VIBE_LOG_FIREFLIES=1     once a second: how much of them is out, how many flashes began
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/fireflies.h"
#include "engine/gpu_particles.h"
#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/water_course.h"

#include <cmath>
#include <cstdlib>

namespace vibe {
void TownLifeSys::fireflies_tick(float dt) {
    static const bool off = std::getenv("VIBE_NO_FIREFLIES") != nullptr;      // VIBE_NO_FIREFLIES=1: none (places/fireflies.cpp)
    static const bool lg = std::getenv("VIBE_LOG_FIREFLIES") != nullptr;      // VIBE_LOG_FIREFLIES=1: how many began to glow, once a second
    if (off || dt <= 0.0f || !eng.env_ || !gpup::on()) return;
    namespace ff = fireflies;
    const float warm = std::clamp(eng.season_w_[1] + 0.4f * eng.season_w_[2] + 0.3f * eng.season_w_[0], 0.0f, 1.0f);
    const float out = ff::out(eng.rt_.time_of_day, eng.sys<OutdoorSys>().outdoor_night(), warm, eng.wx_cur_.rain, eng.wx_cur_.snowfall, eng.env_->water_wind.z);
    static float log_t = 0.0f; static int begun = 0, asked = 0;
    const glm::vec3 eye = eng.sys<CarCrashSys>().cam_eye();
    const auto water = [&](glm::vec2 p) { return std::min(world_river_distance(p.x, p.y), wc::stream_distance(p, eng.rt_.water_level)); };      // (m from the nearest river or brook)
    if (out > 0.01f) {
        const float t = eng.anim_time_, was = t - std::min(dt, 0.25f);
        const int R = int(std::ceil(ff::kReach / ff::kCell));
        const glm::ivec2 c(glm::floor(glm::vec2(eye.x, eye.z) / ff::kCell));
        for (int z = -R; z <= R; ++z) for (int x = -R; x <= R; ++x) {
            if (x * x + z * z > R * R) continue;
            const glm::ivec2 q = c + glm::ivec2(x, z);
            const int k = ff::flash(q.x, q.y, t);
            if (k < 0 || k == ff::flash(q.x, q.y, was)) continue;
            const ff::Glow most = ff::glow(q.x, q.y, k, out);      // (with the best of land: the most there can be)
            if (!most.lit) continue;
            ++asked;
            const glm::vec2 p = most.at;
            const float h = world_ground_height(p.x, p.y, eng.rt_.water_level, 9);
            if (std::abs(h - eye.y) > 60.0f) continue;
            const glm::vec3 n = glm::normalize(glm::vec3(h - world_ground_height(p.x + 2.0f, p.y, eng.rt_.water_level, 9), 2.0f, h - world_ground_height(p.x, p.y + 2.0f, eng.rt_.water_level, 9)));
            const float land = ff::living(p.x, p.y, world_forest(p.x, p.y, h, n.y, eng.rt_.water_level), water(p), h - eng.rt_.water_level, n.y);
            if (land < 0.02f || !ff::glow(q.x, q.y, k, out * land).lit) continue;
            const float floor = std::max(eng.sys<CarGroundSys>().people_ground(p.x, p.y), h);
            if (floor > h + 1.2f) continue;      // (a roof, a bridge)
            gpup::Burst b; b.kind = gpup::Firefly; b.count = 1;
            b.pos = { p.x, floor + most.over, p.y }; b.vel = most.vel;
            b.size = 0.17f; b.size_jit = 0.15f; b.life = ff::kGlow; b.life_jit = 0.2f;
            b.color = glm::vec3(0.62f, 1.0f, 0.16f); b.opacity = most.bright; b.floor_y = floor;
            gpup::emit(b); ++begun;
        }
    }
    if (lg && (log_t += dt) >= 1.0f) {
        const float h = world_ground_height(eye.x, eye.z, eng.rt_.water_level, 9);
        log::infof("[fireflies] out %.2f (warm %.2f night %.2f), %d of %d squares asked began to glow; here: wood %.2f, water %.0f m, %.0f m up", double(out), double(warm), double(eng.sys<OutdoorSys>().outdoor_night()), begun, asked,
                   double(world_forest(eye.x, eye.z, h, 1.0f, eng.rt_.water_level)), double(water({ eye.x, eye.z })), double(h - eng.rt_.water_level));
        log_t = 0.0f; begun = asked = 0;
    }
}
}  // namespace vibe
