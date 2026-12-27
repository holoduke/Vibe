// THE PARAGLIDERS at the volcano (2026-12-25). The rules: engine/gliders.h; the model: tools/outdoor/make_wing.py (levels/city/outdoor/wing.mesh).
//   VIBE_NO_GLIDERS=1            none
//   VIBE_TEST_GLIDER=<i>[,m]     the player's place each frame: m metres (35) from the middle of glider i's circle, toward the coast, at its height, looking at it
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/airfield.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/outdoor.h"
#include "engine/gliders.h"
#include "engine/terrain.h"

namespace vibe {
struct VulkanEngine::OutdoorState::Gliders {
    Model model;
    struct One { Copy copy; Out out; } g[gliders::kCount];
    gliders::Lift lift[gliders::kCount]; bool set = false;
};
namespace {
const OutdoorMat kMats[] = {
    { "g0", -75, { 0.70f, 0.70f, 0.67f } },      { "g1", -75, { 0.60f, 0.10f, 0.03f } },    { "g2", -75, { 0.05f, 0.07f, 0.12f } },      { "under", -1, { 0.52f, 0.52f, 0.50f } },
    { "u1", -1, { 0.60f, 0.10f, 0.03f } }, { "mouth", -1, { 0.03f, 0.03f, 0.035f } },   { "seam", -75, { 0.30f, 0.30f, 0.29f } },  { "line", -75, { 0.20f, 0.17f, 0.10f } },    { "brake", -75, { 0.45f, 0.10f, 0.04f } },
    { "suit", -75, { 0.05f, 0.11f, 0.20f } },    { "suit2", -75, { 0.045f, 0.05f, 0.06f } }, { "helmet", -6, { 0.55f, 0.56f, 0.56f } },  { "visor", -6, { 0.012f, 0.014f, 0.018f } },
    { "glove", -79, { 0.025f, 0.025f, 0.027f } }, { "boot", -79, { 0.050f, 0.036f, 0.026f } }, { "skin", -1, { 0.46f, 0.27f, 0.18f } },  { "harness", -75, { 0.035f, 0.038f, 0.043f } },
    { "pod", -75, { 0.32f, 0.07f, 0.03f } },     { "strap", -75, { 0.028f, 0.028f, 0.030f } }, { "steel", -4, { 0.60f, 0.61f, 0.62f } } };
const glm::vec3 kWing[gliders::kCount][3] = { { { 0.70f, 0.70f, 0.67f }, { 0.62f, 0.13f, 0.02f }, { 0.05f, 0.07f, 0.12f } }, { { 0.03f, 0.22f, 0.48f }, { 0.68f, 0.60f, 0.08f }, { 0.68f, 0.68f, 0.66f } }, { { 0.24f, 0.46f, 0.06f }, { 0.66f, 0.67f, 0.64f }, { 0.04f, 0.09f, 0.06f } } };
const glm::vec3 kSuit[gliders::kCount] = { { 0.05f, 0.11f, 0.20f }, { 0.28f, 0.045f, 0.03f }, { 0.10f, 0.10f, 0.11f } };
} // namespace

void AirfieldSys::gliders_tick(float) {
    static const bool off = std::getenv("VIBE_NO_GLIDERS") != nullptr;      // VIBE_NO_GLIDERS=1: none 
    if (off) return;
    if (!eng.outdoor_->gliders) eng.outdoor_->gliders = new OutdoorState::Gliders{ { "assets/outdoor/wing.mesh", kMats, int(std::size(kMats)), 2600.0f, 3000.0f } };
    OutdoorState::Gliders& S = *eng.outdoor_->gliders;
    const glm::vec3 eye0 = eng.player_.eye_position();
    static const char* own = std::getenv("VIBE_TEST_GLIDER");      // VIBE_TEST_GLIDER=<i>[,m]: the player in the air, m metres from the middle of paraglider i's circle, looking at it
    const char* tp = eng.sys<OutdoorSys>().outdoor_test("GLIDER", own);
    if (!tp && glm::distance(glm::vec2(eye0.x, eye0.z), gliders::kHome[1].at) > 5200.0f) { eng.sys<OutdoorSys>().outdoor_model(&S.model, 1e9f); for (auto& g : S.g) g = {}; return; }      // (nowhere near the volcano)
    if (!S.set) { S.set = true; for (int i = 0; i < gliders::kCount; ++i) S.lift[i] = gliders::Lift(i, [&](float x, float z) { return world_ground_height(x, z, eng.rt_.water_level, 5); }); }
    const float t = eng.anim_time_, night = eng.sys<OutdoorSys>().outdoor_night();
    if (tp) {
        int i = 0; float m = 35.0f; std::sscanf(tp, "%d,%f", &i, &m); i = std::clamp(i, 0, gliders::kCount - 1); const glm::vec2 c = gliders::middle(i, t);
        eng.player_.position = glm::vec3(c.x + m, S.lift[i].at(t), c.y); eng.player_.velocity = glm::vec3(0.0f); OutdoorState::look_at(eng.player_, gliders::pose(i, S.lift[i], t).at + glm::vec3(0, 3, 0));
    }
    const glm::vec3 eye = eng.player_.eye_position(); float nearest = 1e9f;
    const bool want = gliders::out(eng.rt_.time_of_day, eng.env_->water_wind.z, eng.wx_cur_.rain, eng.wx_cur_.thunder, eng.wx_cur_.snowfall, eng.wx_cur_.fog, night);
    for (int i = 0; i < gliders::kCount; ++i) {
        auto& G = S.g[i]; const gliders::Pose p = gliders::pose(i, S.lift[i], t); const float away = glm::distance(eye, p.at);
        if (!eng.sys<OutdoorSys>().outdoor_out(G.out.on, G.out.set, want, p.at + glm::vec3(0, 4, 0), 7.0f, 2550.0f)) { G.copy.placed = false; continue; }
        nearest = std::min(nearest, away);
        const glm::vec3* C = kWing[i];
        if (!OutdoorState::fresh(S.model, G.copy, [&](const OutdoorState::Part& q, CastleMeshGpu& g) {
                if (q.mat == "g0") g.tint = g.fallback = C[0]; else if (q.mat == "g1") g.tint = g.fallback = C[1]; else if (q.mat == "g2") g.tint = g.fallback = C[2]; else if (q.mat == "under") g.tint = g.fallback = C[0] * 0.8f; else if (q.mat == "suit") g.tint = g.fallback = kSuit[i];
            })) continue;
        glm::mat4 M(1.0f); const glm::vec2 a = sailing::ahead(p.yaw), r = sailing::right(p.yaw);
        M[0] = glm::vec4(a.x, 0, a.y, 0); M[2] = glm::vec4(r.x, 0, r.y, 0); M[3] = glm::vec4(p.at, 1.0f);
        M = glm::rotate(glm::rotate(M, p.pitch, glm::vec3(0, 0, 1)), p.bank, glm::vec3(1, 0, 0));      // (wing and pilot lean together: he hangs in the line of what pulls at him)
        for (size_t j = 0; j < S.model.parts.size(); ++j) { OutdoorState::put(S.model, G.copy, j, M, away, night); if (const std::string& q = S.model.parts[j].mat; q == "under" || q == "u1") eng.sys<OutdoorSys>().outdoor_cloth(&G.copy.g[j], C[q == "u1"], 0.42f); if (G.copy.show[j]) eng.outdoor_->draw.push_back(&G.copy.g[j]); }
        G.copy.placed = true; G.copy.at = p.at;
    }
    eng.sys<OutdoorSys>().outdoor_model(&S.model, nearest);
}
void AirfieldSys::gliders_destroy() {
    if (!eng.outdoor_->gliders) return;
    eng.sys<OutdoorSys>().outdoor_model_free(&eng.outdoor_->gliders->model); delete eng.outdoor_->gliders; eng.outdoor_->gliders = nullptr;
}
} // namespace vibe
