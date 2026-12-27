// THE HOT-AIR BALLOONS (2026-12-25). The rules - flights, height, burner, hours: engine/balloons.h; the model: tools/outdoor/make_balloon.py
// (levels/city/outdoor/balloon.mesh). They are there or not only as nobody sees it change (outdoor.cpp outdoor_out).
//   VIBE_NO_BALLOONS=1            none
//   VIBE_TEST_BALLOON=<i>[,m[,h]] balloon i flies at any hour; the player's place each frame: m metres (45) north of it, h (0) over its basket, looking at it
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/balloons.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/vk_engine/state/outdoor.h"
#include "engine/balloons.h"
#include "engine/terrain.h"

namespace vibe {
struct VulkanEngine::OutdoorState::Balloons {
    Model model;
    struct One { Copy copy; Out out; glm::mat4 M{ 1.0f }; float away = 1e9f, burn = 0.0f; } b[balloons::kCount];
    balloons::Course course[balloons::kCount]; bool set = false;
    const One* manned = nullptr;            // the one real people stand in
};
namespace {
const OutdoorMat kMats[] = {
    { "g0", -75, { 0.60f, 0.06f, 0.04f } },       { "g1", -75, { 0.70f, 0.66f, 0.56f } },      { "g2", -75, { 0.70f, 0.42f, 0.04f } },
    { "in0", -1, { 0.6f, 0.06f, 0.04f }, { 0.1f, 0.1f, 0.1f }, 1.0f, true }, { "in1", -1, { 0.7f, 0.66f, 0.56f }, { 0.1f, 0.1f, 0.1f }, 1.0f, true },
    { "tape", -75, { 0.30f, 0.29f, 0.27f } },     { "nomex", -75, { 0.055f, 0.052f, 0.05f } }, { "wicker", -77, { 0.24f, 0.135f, 0.06f } },   { "willow", -77, { 0.33f, 0.195f, 0.09f } },
    { "suede", -79, { 0.115f, 0.060f, 0.032f } }, { "wood", -77, { 0.20f, 0.13f, 0.075f } },   { "pad", -79, { 0.10f, 0.055f, 0.03f } },      { "steel", -4, { 0.60f, 0.61f, 0.62f } },
    { "wire", -2, { 0.33f, 0.34f, 0.35f } },      { "coil", -2, { 0.40f, 0.33f, 0.24f } },     { "red", -74, { 0.50f, 0.03f, 0.02f } },       { "gas", -73, { 0.42f, 0.43f, 0.44f } },
    { "hose", -74, { 0.03f, 0.03f, 0.03f } },     { "blue", -1, { 0.17f, 0.22f, 0.36f }, { 0.04f, 0.07f, 0.16f }, 1.0f, true }, { "fire", -1, { 0.55f, 0.21f, 0.035f }, { 0.36f, 0.11f, 0.01f }, 1.0f, true },
    { "skin", -1, { 0.46f, 0.27f, 0.18f } },      { "hair", -75, { 0.05f, 0.033f, 0.022f } },  { "blond", -75, { 0.32f, 0.21f, 0.10f } },     { "shirt", -75, { 0.10f, 0.17f, 0.25f } },
    { "pilot", -75, { 0.52f, 0.52f, 0.49f } },    { "jeans", -75, { 0.045f, 0.075f, 0.14f } }, { "trousers", -75, { 0.16f, 0.14f, 0.105f } }, { "shoe", -74, { 0.05f, 0.04f, 0.035f } } };
// The three balloons' cloth: two colours by turns, and the band's and crown's.
const glm::vec3 kCloth[balloons::kCount][3] = { { { 0.60f, 0.050f, 0.035f }, { 0.70f, 0.66f, 0.55f }, { 0.68f, 0.38f, 0.03f } },
                                                { { 0.025f, 0.13f, 0.36f }, { 0.68f, 0.44f, 0.05f }, { 0.68f, 0.66f, 0.60f } },
                                                { { 0.04f, 0.26f, 0.16f }, { 0.62f, 0.66f, 0.60f }, { 0.58f, 0.10f, 0.12f } } };
} // namespace

static constexpr float kSoftFlame = 120.0f;      // (m: nearer than this the burner's flame is soft discs, further off the model's)
void BalloonsSys::balloons_tick(float) {
    static const bool off = std::getenv("VIBE_NO_BALLOONS") != nullptr;      // VIBE_NO_BALLOONS=1: none 
    if (off) return;
    if (!eng.outdoor_->balloons) eng.outdoor_->balloons = new OutdoorState::Balloons{ { "assets/outdoor/balloon.mesh", kMats, int(std::size(kMats)), 3600.0f, 4000.0f } };
    OutdoorState::Balloons& S = *eng.outdoor_->balloons;
    if (!S.set) { S.set = true; for (int i = 0; i < balloons::kCount; ++i) S.course[i] = balloons::Course(i, [&](float x, float z) { return world_ground_height(x, z, eng.rt_.water_level, 4); }); }
    const float t = eng.anim_time_, night = eng.sys<OutdoorSys>().outdoor_night();
    int test = -1; float tm = 45.0f, th = 0.0f;
    static const char* own = std::getenv("VIBE_TEST_BALLOON");
    if (const char* tp = eng.sys<OutdoorSys>().outdoor_test("BALLOON", own); tp) {      // VIBE_TEST_BALLOON=<i>[,m[,h]]: balloon i flies at any hour, the player m metres north of it, h over its basket
        std::sscanf(tp, "%d,%f,%f", &test, &tm, &th); test = std::clamp(test, 0, balloons::kCount - 1); }
    float nearest = 1e9f;
    for (int i = 0; i < balloons::kCount; ++i) {
        auto& B = S.b[i]; const float p = balloons::phase(i, t); const glm::vec2 q = balloons::over(i, p);
        const float k = 2.0f * sailing::kPi / 3600.0f;
        const glm::vec3 at(q.x, S.course[i].at(p) + 0.35f * std::sin(t * k * 97.0f + float(i)), q.y);
        if (i == test) { B.out.set = false; eng.player_.position = at + glm::vec3(0.0f, th, tm); eng.player_.velocity = glm::vec3(0.0f); OutdoorState::look_at(eng.player_, at + glm::vec3(0, tm < 12.0f ? 1.5f : 12.0f, 0)); }
        B.away = glm::distance(eng.player_.eye_position(), at + glm::vec3(0, 6, 0));
        const bool want = i == test || balloons::out(i, t, eng.rt_.time_of_day, eng.env_->water_wind.z, eng.wx_cur_.rain, eng.wx_cur_.thunder, eng.wx_cur_.snowfall, eng.wx_cur_.fog, eng.wx_cur_.cover, night);
        if (!eng.sys<OutdoorSys>().outdoor_out(B.out.on, B.out.set, want, at + glm::vec3(0, 13, 0), 14.0f, 3550.0f)) { B.copy.placed = false; continue; }
        nearest = std::min(nearest, B.away);
        B.burn = balloons::burn(i, t);
        glm::mat4 M = glm::rotate(glm::translate(glm::mat4(1.0f), at), balloons::turn(i, t), glm::vec3(0, 1, 0));
        M = glm::rotate(glm::translate(M, glm::vec3(0, 18, 0)), 0.012f * std::sin(t * k * 260.0f + float(i)), glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1.0f), glm::vec3(0, -18, 0));      // (the car hangs under the bag and swings a little)
        B.M = M; B.copy.at = at;
        const glm::vec3* C = kCloth[i];
        if (!OutdoorState::fresh(S.model, B.copy, [&](const OutdoorState::Part& p, CastleMeshGpu& g) {
                if (p.mat == "g0" || p.mat == "in0") g.tint = g.fallback = C[0]; else if (p.mat == "g1" || p.mat == "in1") g.tint = g.fallback = C[1]; else if (p.mat == "g2") g.tint = g.fallback = C[2];
            })) continue;
        const float flick = 1.0f + 0.10f * std::sin(t * 71.0f) + 0.07f * std::sin(t * 113.0f + 1.0f);
        const glm::mat4 flame = glm::translate(M, balloons::kBurner) * glm::scale(glm::mat4(1.0f), glm::vec3(0.50f + 0.22f * B.burn, std::max(B.burn * flick, 0.02f), 0.50f + 0.22f * B.burn));
        // the cloth from under: the day shining through it, and the burner's light on it
        const float day = 1.0f - night, shine = 0.62f * day + 0.02f + B.burn * (0.25f + 1.1f * night);
        for (size_t j = 0; j < S.model.parts.size(); ++j) {
            const OutdoorState::Part& p = S.model.parts[j]; const bool fl = p.set == "flame";
            if (fl && (B.burn < 0.05f || B.away < kSoftFlame)) { B.copy.show[j] = 0; continue; }      // (near by the flame is soft discs of light: balloons_glows)
            OutdoorState::put(S.model, B.copy, j, fl ? flame : M, B.away, 1.0f);
            if (!B.copy.show[j]) continue;
            if (p.glow != glm::vec3(0.0f)) B.copy.g[j].emissive = glm::vec4(p.set == "inside" ? B.copy.g[j].tint * shine : p.glow, 2.0f);
            eng.outdoor_->draw.push_back(&B.copy.g[j]);
        }
        B.copy.placed = true;
    }
    eng.sys<OutdoorSys>().outdoor_model(&S.model, nearest);
}
void BalloonsSys::balloons_lamps(glm::vec3, float night) const {
    if (!eng.outdoor_->balloons) return;
    for (const auto& B : eng.outdoor_->balloons->b) {
        if (!B.out.on || !B.copy.placed || B.burn < 0.05f || B.away > 400.0f) continue;
        LightIn L; L.pos = glm::vec3(B.M * glm::vec4(balloons::kBurner + glm::vec3(0, 0.7f, 0), 1.0f)); L.reach = 22.0f; L.size = 0.25f; L.falloff = -3.0f; L.col = glm::vec3(5.0f, 2.4f, 0.8f) * (B.burn * (0.35f + 0.65f * night)); light_list_add(L);
    }
}
void BalloonsSys::balloons_glows(glm::vec3, float night, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow) const {
    if (!eng.outdoor_->balloons) return;
    for (const auto& B : eng.outdoor_->balloons->b)
        if (B.out.on && B.copy.placed && B.burn > 0.05f) glow(glm::vec3(B.M * glm::vec4(balloons::kBurner + glm::vec3(0, 0.9f, 0), 1.0f)), 0.75f, 2.0f, 500.0f, glm::vec3(1.1f, 0.50f, 0.14f) * (B.burn * (0.12f + 0.55f * night)));
    // THE FLAME NEAR BY: a row of soft discs up each burner's jet, blue at the foot, wide and orange in the middle, thin and
    // red at the tip, licking a little from side to side. (The model's own flame is a turned solid with a hard edge: only from afar.)
    const float now = eng.anim_time_;
    for (const auto& B : eng.outdoor_->balloons->b) {
        if (!B.out.on || !B.copy.placed || B.burn < 0.05f || B.away >= kSoftFlame) continue;
        const float len = 2.5f * B.burn * (1.0f + 0.10f * std::sin(now * 71.0f) + 0.07f * std::sin(now * 113.0f + 1.0f));
        for (int side = -1; side <= 1; side += 2)
            for (int n = 0; n < 11; ++n) {
                const float u = float(n) / 10.0f, lick = 0.05f * u * std::sin(now * 23.0f - 7.0f * u + float(side));
                const float w = 0.07f + 0.20f * std::sin(3.14159f * std::pow(u, 0.6f) * 0.92f);
                const glm::vec3 col = u < 0.15f ? glm::vec3(0.12f, 0.25f, 0.9f) : glm::mix(glm::vec3(1.5f, 0.75f, 0.22f), glm::vec3(0.8f, 0.20f, 0.04f), u);
                glow(glm::vec3(B.M * glm::vec4(balloons::kBurner + glm::vec3(lick, 0.05f + len * u, 0.16f * float(side)), 1.0f)), w, 0.0f, 500.0f, col * (0.5f * B.burn));
            }
    }
}
// Three in the basket: real people in the nearest one while it is near (the model carries stand-ins from 80 m on), where make_balloon.py has them.
namespace {
struct Aboard { glm::vec3 at, faces, hand[2]; int hands; };      // (the model's frame; hands: bit 0 the left one, bit 1 the right one)
constexpr Aboard kAboard[3] = { { { -0.08f, 0.055f, 0.0f }, { 1, 0, 0 }, { { 0.10f, 2.06f, -0.16f }, { 0, 0, 0 } }, 1 },
                                { { 0.40f, 0.055f, -0.28f }, { 0.71f, 0, -0.71f }, { { 0.52f, 1.19f, -0.57f }, { 0.74f, 1.19f, -0.30f } }, 3 },
                                { { -0.46f, 0.055f, 0.24f }, { -0.42f, 0, 0.91f }, { { -0.36f, 1.19f, 0.56f }, { -0.73f, 1.19f, 0.36f } }, 3 } };
}
void BalloonsSys::balloons_people(npc::View* v) const {
    if (!eng.outdoor_->balloons) return;
    const OutdoorState::Balloons::One* near_b = nullptr;
    for (const auto& B : eng.outdoor_->balloons->b) if (B.out.on && B.copy.placed && B.away < 80.0f && (!near_b || B.away < near_b->away)) near_b = &B;
    eng.outdoor_->balloons->manned = near_b;
    if (!near_b) return;
    for (int k = 0; k < 3; ++k) {
        npc::View& q = v[k]; const glm::vec3 f = glm::mat3(near_b->M) * kAboard[k].faces;
        q.hidden = false; q.pose = npc::Pose::Stand; q.style = 0; q.look = uint8_t((int(npc::Dress::Civilian) << 4) | ((5 * k + 2) & 7));
        q.pos = q.aim = glm::vec3(near_b->M * glm::vec4(kAboard[k].at, 1.0f)); q.yaw = std::atan2(f.x, -f.z);
    }
}
int BalloonsSys::balloons_hands(int i, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const {
    if (!eng.outdoor_->balloons || !eng.outdoor_->balloons->manned || i >= 3) return 0;
    const glm::mat4& M = eng.outdoor_->balloons->manned->M; const glm::mat3 R(M); const Aboard& A = kAboard[i];
    look = glm::vec3(M * glm::vec4(A.at + A.faces * 60.0f + glm::vec3(0, i ? -22.0f : 4.0f, 0), 1.0f));
    for (int h = 0; h < 2; ++h) {
        grip[h] = glm::vec3(M * glm::vec4(A.hand[h], 1.0f));
        fingers[h] = glm::normalize(R * (i ? A.faces + glm::vec3(0, -0.25f, 0) : glm::vec3(0.5f, 0.75f, 0.0f))); palm[h] = glm::normalize(R * (i ? glm::vec3(0, -1, 0) : glm::vec3(0.8f, -0.5f, 0.0f)));
    }
    return A.hands;
}
void BalloonsSys::balloons_destroy() {

    if (!eng.outdoor_->balloons) return;
    eng.sys<OutdoorSys>().outdoor_model_free(&eng.outdoor_->balloons->model); delete eng.outdoor_->balloons; eng.outdoor_->balloons = nullptr;
}
} // namespace vibe
