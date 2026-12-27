// THE KITES on Shoreside's beach and who holds them (2026-12-25). The rules: engine/kites.h; the models: tools/outdoor/make_kites.py
// (levels/city/outdoor/kites.mesh). The holders are people of the views (npc_world.cpp), their hands at the reel the line comes from.
//   VIBE_NO_KITES=1            none
//   VIBE_TEST_KITE=<i>[,m]     the player's place each frame: m metres (6) up the beach from holder i, looking at them; m under 0: -m metres from the kite, a little under its line
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/balloons.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/outdoor.h"
#include "engine/kites.h"

namespace vibe {
struct VulkanEngine::OutdoorState::Kites {
    Model model;
    struct One {
        Copy kite, tail[kites::kTail], line[kites::kLine], reel; Out out; bool set = false;
        glm::vec3 feet{ 0.0f }, hand{ 0.0f }; float yaw = 0.0f, away = 1e9f; kites::Pose pose{};
    } k[kites::kCount];
};
namespace {
const OutdoorMat kMats[] = { { "g0", -75, { 0.62f, 0.05f, 0.04f } }, { "g1", -75, { 0.70f, 0.46f, 0.04f } }, { "g2", -75, { 0.04f, 0.13f, 0.40f } }, { "u0", -1, { 0.62f, 0.05f, 0.04f } }, { "u1", -1, { 0.70f, 0.46f, 0.04f } }, { "u2", -1, { 0.04f, 0.13f, 0.40f } }, { "spar", -74, { 0.04f, 0.04f, 0.045f } }, { "line", -75, { 0.55f, 0.55f, 0.52f } }, { "reel", -74, { 0.60f, 0.10f, 0.04f } } };
const glm::vec3 kCloth[kites::kCount][3] = { { { 0.62f, 0.05f, 0.04f }, { 0.70f, 0.46f, 0.04f }, { 0.04f, 0.13f, 0.40f } }, { { 0.03f, 0.20f, 0.46f }, { 0.68f, 0.67f, 0.62f }, { 0.60f, 0.08f, 0.05f } }, { { 0.20f, 0.44f, 0.05f }, { 0.68f, 0.30f, 0.03f }, { 0.36f, 0.05f, 0.30f } } };
} // namespace

void BalloonsSys::kites_tick(float) {
    static const bool off = std::getenv("VIBE_NO_KITES") != nullptr;      // VIBE_NO_KITES=1: none 
    if (off) return;
    if (!eng.outdoor_->kites) eng.outdoor_->kites = new OutdoorState::Kites{ { "assets/outdoor/kites.mesh", kMats, int(std::size(kMats)), 520.0f, 620.0f } };
    OutdoorState::Kites& S = *eng.outdoor_->kites;
    const float t = eng.anim_time_, night = eng.sys<OutdoorSys>().outdoor_night(), wind = eng.env_->water_wind.z;
    const glm::vec2 blows = glm::normalize(glm::vec2(eng.env_->water_wind) + glm::vec2(1e-5f, 0.0f));
    static const char* own = std::getenv("VIBE_TEST_KITE");
    if (const char* tp = eng.sys<OutdoorSys>().outdoor_test("KITE", own); tp) {      // VIBE_TEST_KITE=<i>[,m]: the player m metres from kite holder i (m under 0: -m metres from the kite)
        int i = 0; float m = 6.0f; std::sscanf(tp, "%d,%f", &i, &m); i = std::clamp(i, 0, kites::kCount - 1); const float am = std::abs(m); const glm::vec2 q = kites::kFlyer[i].at + glm::vec2(-am, 0.35f * am);
        eng.player_.position = glm::vec3(q.x, eng.sys<CarGroundSys>().car_ground(q.x, q.y) + (eng.player_.eye_position().y - eng.player_.position.y > 0.5f ? 0.0f : 1.7f), q.y); eng.player_.velocity = glm::vec3(0.0f);
        const glm::vec3 k = m > 0.0f && S.k[i].set ? S.k[i].feet + glm::vec3(0, m < 4.0f ? 1.1f : 2.6f, 0) : S.k[i].pose.knot;      // (m under 0: at the kite)
        if (m < 0.0f && S.k[i].set) eng.player_.position = k + glm::normalize(S.k[i].hand - k + glm::vec3(0.0f, 0.0f, 0.25f * glm::distance(S.k[i].hand, k))) * am;
        OutdoorState::look_at(eng.player_, k);
    }
    const glm::vec3 eye = eng.player_.eye_position(); float nearest = 1e9f;
    for (int i = 0; i < kites::kCount; ++i) {
        auto& K = S.k[i]; const kites::Flyer& F = kites::kFlyer[i];
        const glm::vec2 span(eye.x - F.at.x, eye.z - F.at.y);
        if (glm::length(span) > 700.0f) { K.out = {}; K.set = false; K.away = 1e9f; continue; }
        if (!K.set || int(t) != int(t - 0.02f)) { K.feet = glm::vec3(F.at.x, eng.sys<CarGroundSys>().car_ground(F.at.x, F.at.y), F.at.y); K.set = true; }
        K.away = glm::distance(eye, K.feet);
        const bool want = kites::out(i, eng.rt_.time_of_day, wind, eng.wx_cur_.rain, eng.wx_cur_.thunder, eng.wx_cur_.snowfall, night);
        const glm::vec3 mid = K.feet + glm::vec3(blows.x, 1.0f, blows.y) * (0.35f * F.line);
        if (!eng.sys<OutdoorSys>().outdoor_out(K.out.on, K.out.set, want, mid, 0.55f * F.line, 480.0f)) { K.kite.placed = false; continue; }
        nearest = std::min(nearest, K.away);
        const glm::vec3 dir = kites::along(i, t, blows, wind); K.yaw = std::atan2(blows.x, -blows.y) + 0.35f * sailing::wrap(std::atan2(dir.x, -dir.z) - std::atan2(blows.x, -blows.y));
        const glm::vec2 a = sailing::ahead(K.yaw), r = sailing::right(K.yaw);
        const float tug = 0.02f * std::sin(t * 1.3963f + float(i)) + 0.012f * std::sin(t * 3.6652f + 2.0f * float(i));
        K.hand = K.feet + glm::vec3(a.x, 0, a.y) * (0.36f + tug) + glm::vec3(0, 1.12f + 0.6f * tug, 0);
        const glm::vec3 from = K.hand + dir * 0.05f;
        K.pose = kites::pose(i, from, t, blows, wind);
        const glm::vec3* C = kCloth[i]; const auto paint = [&](const OutdoorState::Part& p, CastleMeshGpu& g) { if (p.mat == "g0") g.tint = g.fallback = C[0]; else if (p.mat == "g1") g.tint = g.fallback = C[1]; else if (p.mat == "g2") g.tint = g.fallback = C[2]; };
        if (!OutdoorState::fresh(S.model, K.kite, paint)) continue;
        OutdoorState::fresh(S.model, K.reel, paint); for (auto& c : K.tail) OutdoorState::fresh(S.model, c, paint); for (auto& c : K.line) OutdoorState::fresh(S.model, c, paint);
        const kites::Pose& P = K.pose; const char set[3] = { 'k', char('0' + F.kind), 0 };
        const auto draw = [&](OutdoorState::Copy& c, const char* s, const glm::mat4& M, const char* only = nullptr) {
            for (size_t j = 0; j < S.model.parts.size(); ++j) if (S.model.parts[j].set == s && (!only || S.model.parts[j].mat == only)) { OutdoorState::put(S.model, c, j, M, K.away, night); if (S.model.parts[j].mat[0] == 'u') eng.sys<OutdoorSys>().outdoor_cloth(&c.g[j], C[S.model.parts[j].mat[1] - '0'], 0.62f); if (c.show[j]) eng.outdoor_->draw.push_back(&c.g[j]); }
            c.placed = true;
        };
        // (make_kites.py: x nose, y port, z out of the back; in the game's axes x nose, y back, z starboard)
        glm::mat4 M(1.0f); M[0] = glm::vec4(P.nose, 0); M[1] = glm::vec4(P.back, 0); M[2] = glm::vec4(-P.port, 0); M[3] = glm::vec4(P.knot, 1);
        draw(K.kite, set, M);
        if (F.kind != 2) {      // the tail
            glm::vec3 at = P.knot + P.back * 0.42f + P.nose * (F.kind ? -0.78f : -0.52f);
            for (int j = 0; j < kites::kTail; ++j) {
                const glm::vec3 d = kites::tail_dir(P, j, t, blows, wind), x = -d, s = glm::normalize(glm::cross(x, glm::mix(P.back, glm::vec3(0, 1, 0), 0.5f)));
                glm::mat4 T(1.0f); T[0] = glm::vec4(x, 0); T[2] = glm::vec4(s * (1.0f - 0.06f * float(j)), 0); T[1] = glm::vec4(glm::cross(s, x), 0); T[3] = glm::vec4(at, 1); draw(K.tail[j], "tail", T); at += d * kites::kPiece;
            }
        }
        // the line: straight pieces along its sag, as thick as a line is close by and never under what a pixel can show
        for (int j = 0; j < kites::kLine; ++j) {
            const glm::vec3 p = kites::line(from, P.knot, float(j) / kites::kLine), q = kites::line(from, P.knot, float(j + 1) / kites::kLine), d = q - p;
            const float w = std::max(0.0011f, 0.00052f * glm::distance(eye, glm::clamp(eye, glm::min(p, q), glm::max(p, q)))); const glm::vec3 x = glm::normalize(d), s = glm::normalize(glm::cross(x, glm::vec3(0.1f, 1, 0.2f)));
            glm::mat4 T(1.0f); T[0] = glm::vec4(d, 0); T[2] = glm::vec4(s * w, 0); T[1] = glm::vec4(glm::cross(s, x) * w, 0); T[3] = glm::vec4(p, 1); draw(K.line[j], "cord", T);
        }
        glm::mat4 R(1.0f); R[0] = glm::vec4(a.x, 0, a.y, 0); R[2] = glm::vec4(r.x, 0, r.y, 0); R[3] = glm::vec4(K.hand, 1); draw(K.reel, "reel", R);
    }
    eng.sys<OutdoorSys>().outdoor_model(&S.model, nearest);
}
void BalloonsSys::kites_people(npc::View* v) const {
    if (!eng.outdoor_->kites) return;
    for (int i = 0; i < kites::kCount; ++i) {
        const auto& K = eng.outdoor_->kites->k[i]; if (!K.out.on || !K.set || K.away > 160.0f) continue;
        npc::View& q = v[i]; q.hidden = false; q.pose = npc::Pose::Stand; q.style = 0; q.look = uint8_t((int(npc::Dress::Beach) << 4) | (kites::kFlyer[i].look & 7)); q.pos = q.aim = K.feet; q.yaw = K.yaw;
    }
}
int BalloonsSys::kites_hands(int i, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const {
    if (!eng.outdoor_->kites || i >= kites::kCount) return 0;
    const auto& K = eng.outdoor_->kites->k[i]; const glm::vec2 a = sailing::ahead(K.yaw), r = sailing::right(K.yaw); const glm::vec3 A(a.x, 0, a.y), R(r.x, 0, r.y);
    look = K.pose.knot;
    for (int h = 0; h < 2; ++h) { const float s = h ? 1.0f : -1.0f; grip[h] = K.hand + R * (0.125f * s); fingers[h] = glm::normalize(A * 0.75f - R * (0.45f * s) + glm::vec3(0, 0.25f, 0)); palm[h] = glm::normalize(glm::vec3(0, -1, 0) + A * 0.25f); }
    return 3;
}
void BalloonsSys::kites_destroy() {
    if (!eng.outdoor_->kites) return;
    eng.sys<OutdoorSys>().outdoor_model_free(&eng.outdoor_->kites->model); delete eng.outdoor_->kites; eng.outdoor_->kites = nullptr;
}
} // namespace vibe
