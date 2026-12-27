// BUTTERFLIES AND BUMBLEBEES over the flowering ground near the eye (2026-12-25). The rules: engine/butterflies.h; the models:
// tools/outdoor/make_insects.py (levels/city/outdoor/insects.mesh). Where flowers grow: the coast's meadow (shaders/shoreside_meadow.glsl) and the fields
// (flower_fields_), the very shapes the plants are set by.
//   VIBE_NO_INSECTS=1            none
//   VIBE_TEST_INSECT=<k>[,m]     the player's place each frame: m metres (0.6) from the nearest insect of kind k (0 orange, 1 white, 2 blue, 3 bee), looking down at it
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/outdoor.h"
#include "engine/butterflies.h"
#include "../../../../shaders/shoreside_meadow.glsl"

namespace vibe {
struct VulkanEngine::OutdoorState::Insects {
    Model model;
    struct One { Copy c; int x = 0, z = 0; bool used = false; };
    One o[24]; std::vector<size_t> parts[butterflies::kSpecies];
    uint32_t version = 0; int tx = 0, tz = 0; bool found = false; int kind = -1; float idle = 1e9f;
};
namespace {
const OutdoorMat kMats[] = { { "black", -75, { 0.020f, 0.017f, 0.015f } }, { "dot", -75, { 0.66f, 0.64f, 0.58f } }, { "vein", -75, { 0.20f, 0.055f, 0.012f } }, { "orange", -75, { 0.62f, 0.19f, 0.020f } },
    { "white", -75, { 0.66f, 0.67f, 0.58f } }, { "grey", -75, { 0.075f, 0.070f, 0.065f } }, { "edge", -75, { 0.60f, 0.61f, 0.62f } }, { "navy", -75, { 0.025f, 0.035f, 0.11f } }, { "blue", -75, { 0.12f, 0.26f, 0.62f } },
    { "fur", -75, { 0.022f, 0.018f, 0.015f } }, { "gold", -75, { 0.60f, 0.36f, 0.035f } }, { "gauze", -3, { 0.20f, 0.20f, 0.19f } } };
// shaders/flower_drift.glsl in C++ (its literals are doubles here): the two have to stay the same.
float flower_drift(glm::vec2 delta, float radius, float fringe, float noise) {
    const glm::vec2 p = delta / radius;
    const float bend = 0.19f * std::sin(5.2f * p.y) + 0.11f * std::sin(10.3f * p.y + 1.1f), across = p.x - bend + 0.24f * p.y;
    const float d = glm::length(glm::vec2(across * 2.45f, p.y * 1.23f)), edge = fringe / radius;
    return (1.0f - glm::smoothstep(1.0f - edge, 1.0f, d + noise * edge)) * (1.0f - glm::smoothstep(0.94f, 1.0f, glm::dot(p, p)));
}
} // namespace

// How thick the flowers stand at a place, 0..1.
float TownLifeSys::insects_flowers(glm::vec2 p) const {
    float f = shoreside_meadow::coast_meadow(p);
    for (const glm::vec4& F : eng.flower_fields_) if (const glm::vec2 d = p - glm::vec2(F.x, F.y); F.z > 1.0f && glm::dot(d, d) < F.z * F.z) f = std::max(f, flower_drift(d, F.z, F.w, 0.0f));
    return f;
}
void TownLifeSys::insects_tick(float dt) {
    static const bool off = std::getenv("VIBE_NO_INSECTS") != nullptr;      // VIBE_NO_INSECTS=1: none (butterflies, bumblebees)
    if (off) return;
    namespace bf = butterflies;
    if (!eng.outdoor_->insects) eng.outdoor_->insects = new OutdoorState::Insects{ { "assets/outdoor/insects.mesh", kMats, int(std::size(kMats)), 40.0f, 90.0f } };
    OutdoorState::Insects& S = *eng.outdoor_->insects;
    const float t = eng.anim_time_;
    static const char* own = std::getenv("VIBE_TEST_INSECT");
    if (const char* tp = eng.sys<OutdoorSys>().outdoor_test("INSECT", own); tp) {      // VIBE_TEST_INSECT=<k>[,m]: the player m metres from the nearest insect of kind k (0 orange, 1 white, 2 blue, 3 bee)
        int k = 0; float m = 0.6f; std::sscanf(tp, "%d,%f", &k, &m); const glm::ivec2 c(glm::floor(glm::vec2(eng.player_.position.x, eng.player_.position.z) / bf::kCell));
        if (k != S.kind) { S.kind = k; S.found = false; }
        for (int r = 0; r < 12 && !S.found; ++r) for (int z = -r; z <= r && !S.found; ++z) for (int x = -r; x <= r && !S.found; ++x) {
            const bf::One o = bf::of(c.x + x, c.y + z, insects_flowers((glm::vec2(c + glm::ivec2(x, z)) + 0.5f) * bf::kCell)); if (o.there && o.species == k) { S.found = true; S.tx = c.x + x; S.tz = c.y + z; } }
        if (S.found) {
            const bf::One o = bf::of(S.tx, S.tz, 1.0f); const glm::vec3 p = bf::where(o, t); const glm::vec3 at(p.x, eng.sys<CarGroundSys>().car_ground(p.x, p.z) + p.y, p.z), eye = at + glm::vec3(0.0f, 0.55f * m, 0.84f * m);
            eng.player_.position += eye - eng.player_.eye_position(); eng.player_.velocity = glm::vec3(0.0f); eng.player_.yaw = 0.0f; eng.player_.pitch = -0.58f;
        }
    }
    const glm::vec3 eye = eng.player_.eye_position();
    const float about = bf::busy(eng.rt_.time_of_day, eng.env_->water_wind.z, eng.wx_cur_.rain, eng.wx_cur_.snowfall, eng.sys<OutdoorSys>().outdoor_night());
    for (auto& o : S.o) o.used = false;
    bool any = false;
    if (about > 0.01f && eye.y < eng.sys<CarGroundSys>().car_ground(eye.x, eye.z) + 25.0f) {
        const int R = int(std::ceil((bf::kReach + 4.0f) / bf::kCell)); const glm::ivec2 c(glm::floor(glm::vec2(eye.x, eye.z) / bf::kCell));
        for (int z = -R; z <= R; ++z) for (int x = -R; x <= R; ++x) {
            const glm::ivec2 q = c + glm::ivec2(x, z); const float f = insects_flowers((glm::vec2(q) + 0.5f) * bf::kCell); if (f < 0.05f) continue;
            any = true; const bf::One o = bf::of(q.x, q.y, f); if (!o.there) continue;
            const bf::Pose p = bf::pose(o, t); const float flat = glm::distance(glm::vec2(p.at.x, p.at.z), glm::vec2(eye.x, eye.z)); if (flat > bf::kReach) continue;
            const glm::vec3 at(p.at.x, eng.sys<CarGroundSys>().car_ground(p.at.x, p.at.z) + p.at.y, p.at.z); const float away = glm::distance(at, eye), size = bf::size(away) * about; if (size < 0.03f || !S.model.made) continue;
            // its own record, kept as long as it is in reach
            OutdoorState::Insects::One* s = nullptr; for (auto& e : S.o) if (e.c.placed && e.x == q.x && e.z == q.y) s = &e;
            if (!s) for (auto& e : S.o) if (!e.used && !e.c.placed) { s = &e; break; }
            if (!s) continue;
            s->used = true; s->x = q.x; s->z = q.y; if (!OutdoorState::fresh(S.model, s->c, {})) continue;
            const glm::vec2 a = sailing::ahead(p.yaw), r = sailing::right(p.yaw); glm::mat4 M(1.0f);
            M[0] = glm::vec4(a.x, 0, a.y, 0); M[2] = glm::vec4(r.x, 0, r.y, 0); M[3] = glm::vec4(at, 1); M = glm::scale(glm::rotate(M, p.pitch, glm::vec3(0, 0, 1)), glm::vec3(size));
            if (S.version != S.model.version) { S.version = S.model.version; for (auto& v : S.parts) v.clear(); for (size_t j = 0; j < S.model.parts.size(); ++j) if (const std::string& n = S.model.parts[j].set; n.size() == 2) S.parts[n[1] - '0'].push_back(j); }
            const glm::mat4 L = glm::rotate(M, p.wing, glm::vec3(1, 0, 0)), Q = glm::rotate(M, -p.wing, glm::vec3(1, 0, 0));      // (port is -z: a turn about x lifts it)
            for (size_t j : S.parts[o.species]) { const char side = S.model.parts[j].set[0]; OutdoorState::put(S.model, s->c, j, side == 'l' ? L : side == 'r' ? Q : M, away, 0.0f); eng.outdoor_->draw.push_back(&s->c.g[j]); }
            s->c.placed = true;
        }
    }
    for (auto& o : S.o) if (!o.used) o.c.placed = false;
    S.idle = any ? 0.0f : S.idle + dt;      // (given back twenty seconds after the last flowers)
    eng.sys<OutdoorSys>().outdoor_model(&S.model, any ? 0.0f : S.idle < 20.0f ? 60.0f : 1e9f);
}
void TownLifeSys::insects_destroy() {
    if (!eng.outdoor_->insects) return;
    eng.sys<OutdoorSys>().outdoor_model_free(&eng.outdoor_->insects->model); delete eng.outdoor_->insects; eng.outdoor_->insects = nullptr;
}
} // namespace vibe
