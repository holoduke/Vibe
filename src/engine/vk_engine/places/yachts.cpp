// THE SAILING YACHTS off the coast (2026-12-25). The rules - rounds, speeds, sails, who is out: engine/sailing.h; the model:
// tools/outdoor/make_yacht.py (levels/city/outdoor/yacht.mesh). Five sail slow rounds, two lie at anchor. Where they are follows from the shared
// clock; the wind they trim to is the weather's (env_->sea_wind), the water they lift on the game's own.
//   VIBE_NO_YACHTS=1            none
//   VIBE_TEST_YACHT=<i>[,m[,deg]] the player's place each frame: m metres (30) from yacht i, deg (90) round from her bow to starboard, looking at her (0..4 sailing, 5, 6 at anchor)
// The clock for pictures: VIBE_TEST_ANIM_TIME, VIBE_TEST_ANIM_FROM.
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/yachts.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/vk_engine/state/outdoor.h"
#include "engine/gpu_particles.h"
#include "engine/sailing.h"
#include "engine/speedboat.h"

namespace vibe {
using namespace sailing;
struct VulkanEngine::OutdoorState::Yachts {
    Model model;
    struct Boat {
        Copy copy; Out out; Point at; Trim trim;
        glm::vec3 want{ 0.0f }, lift{ 0.0f };              // heave (m), pitch, roll (rad) of the water under her
        bool set = false;
        float bow = 0.0f, wake = 0.0f, ring = 0.0f, full = 0.0f;
        glm::mat4 M{ 1.0f };
        float away = 1e9f;
    } b[kCount];
    uint32_t version = 0, frame = 0;
};

namespace {
enum Role : uint8_t { Hull, MainP, MainS, JibP, JibS, Boom, Wheel, Nav, Crew, Moored };      // what a part of the model does (its set's name)
const OutdoorMat kMats[] = {
    { "gel", -6, { 0.70f, 0.71f, 0.70f } },        { "paint", -6, { 0.70f, 0.71f, 0.70f } },     { "accent", -6, { 0.30f, 0.05f, 0.03f } },   { "foul", -73, { 0.045f, 0.055f, 0.085f } },
    { "teak", 17, { 0.86f, 0.70f, 0.52f }, {}, 1.0f }, { "steel", -4, { 0.62f, 0.63f, 0.64f } }, { "chain", -2, { 0.36f, 0.36f, 0.35f } },     { "wire", -2, { 0.34f, 0.35f, 0.36f } },
    { "spar", -73, { 0.52f, 0.53f, 0.54f } },      { "black", -74, { 0.022f, 0.023f, 0.025f } }, { "window", -6, { 0.010f, 0.013f, 0.016f } }, { "glass", -3, { 0.10f, 0.12f, 0.12f } },
    { "canvas", -75, { 0.040f, 0.065f, 0.120f } }, { "sail", -75, { 0.74f, 0.73f, 0.68f } },     { "batten", -75, { 0.52f, 0.52f, 0.50f } },   { "band", -75, { 0.040f, 0.065f, 0.120f } },
    { "rope", -75, { 0.55f, 0.52f, 0.45f } },      { "cushion", -79, { 0.44f, 0.42f, 0.37f } },  { "screen", -6, { 0.02f, 0.05f, 0.06f } },    { "ring", -74, { 0.74f, 0.17f, 0.03f } },
    { "navred", -1, { 0.45f, 0.03f, 0.02f }, { 3.6f, 0.13f, 0.07f } }, { "navgreen", -1, { 0.03f, 0.36f, 0.14f }, { 0.14f, 3.2f, 0.9f } }, { "navwhite", -1, { 0.70f, 0.70f, 0.66f }, { 3.4f, 3.1f, 2.6f } },
    { "anchor", -1, { 0.70f, 0.70f, 0.66f }, { 3.4f, 3.1f, 2.6f } }, { "cabin", -6, { 0.012f, 0.014f, 0.016f }, { 0.13f, 0.070f, 0.026f } },
    { "skin", -1, { 0.46f, 0.27f, 0.18f } },       { "hair", -75, { 0.07f, 0.045f, 0.03f } },    { "cap", -75, { 0.60f, 0.60f, 0.57f } },      { "shirt", -75, { 0.56f, 0.55f, 0.52f } },
    { "shorts", -75, { 0.10f, 0.13f, 0.20f } },    { "jacket", -75, { 0.05f, 0.09f, 0.17f } },   { "trousers", -75, { 0.32f, 0.28f, 0.21f } }, { "white", -74, { 0.60f, 0.60f, 0.58f } } };
// Each her own colours: the hull, the canvas and stripe.
const glm::vec3 kHull[kCount] = { { 0.70f, 0.71f, 0.70f }, { 0.018f, 0.035f, 0.090f }, { 0.68f, 0.68f, 0.64f }, { 0.42f, 0.53f, 0.55f }, { 0.20f, 0.028f, 0.030f }, { 0.72f, 0.72f, 0.70f }, { 0.025f, 0.075f, 0.060f } };
const glm::vec3 kCloth[kCount] = { { 0.040f, 0.065f, 0.120f }, { 0.52f, 0.49f, 0.42f }, { 0.16f, 0.035f, 0.035f }, { 0.050f, 0.055f, 0.060f }, { 0.44f, 0.40f, 0.33f }, { 0.030f, 0.085f, 0.110f }, { 0.46f, 0.43f, 0.36f } };
const glm::vec3 kSail[kCount] = { { 0.74f, 0.73f, 0.68f }, { 0.76f, 0.75f, 0.71f }, { 0.72f, 0.69f, 0.61f }, { 0.75f, 0.75f, 0.73f }, { 0.74f, 0.72f, 0.65f }, { 0.74f, 0.73f, 0.68f }, { 0.74f, 0.73f, 0.68f } };
constexpr glm::vec3 kPortLamp{ 5.62f, 1.72f, -0.40f }, kStarLamp{ 5.62f, 1.72f, 0.40f }, kSternLamp{ -6.12f, 1.75f, 0.0f };
glm::vec3 on(const glm::mat4& M, glm::vec3 p) { return glm::vec3(M * glm::vec4(p, 1.0f)); }
} // namespace

void YachtsSys::yachts_tick(float dt) {
    static const bool off = std::getenv("VIBE_NO_YACHTS") != nullptr;      // VIBE_NO_YACHTS=1: none 
    if (off || !eng.rt_.water_enabled) return;
    if (!eng.outdoor_->yachts) eng.outdoor_->yachts = new OutdoorState::Yachts{ { "assets/outdoor/yacht.mesh", kMats, int(std::size(kMats)), 3500.0f, 3900.0f, true }, {} };
    OutdoorState::Yachts& Y = *eng.outdoor_->yachts;
    const float t = eng.anim_time_, night = eng.sys<OutdoorSys>().outdoor_night();
    const glm::vec4 W = eng.env_->water_wind; const glm::vec2 blows = glm::normalize(glm::vec2(W) + glm::vec2(1e-5f, 0.0f));
    const float wind = std::max(eng.env_->sea_wind, 2.0f);
    static const char* own = std::getenv("VIBE_TEST_YACHT");
    if (const char* tp = eng.sys<OutdoorSys>().outdoor_test("YACHT", own); tp) {      // VIBE_TEST_YACHT=<i>[,m[,deg]]: the player m metres from yacht i, deg round from her bow, looking at her
        int i = 0; float m = 30.0f, deg = 90.0f; std::sscanf(tp, "%d,%f,%f", &i, &m, &deg); i = std::clamp(i, 0, kCount - 1);
        const Point p = place(i, t, blows); const glm::vec2 q = p.at + ahead(p.yaw + deg * kDeg) * m;
        eng.player_.position = glm::vec3(q.x, eng.rt_.water_level + water_level_off(q.x, q.y) + 0.018f * m + 2.6f, q.y); eng.player_.velocity = glm::vec3(0.0f);
        OutdoorState::look_at(eng.player_, glm::vec3(p.at.x, eng.rt_.water_level + (m < 14.0f ? 2.0f : 6.0f), p.at.y));
    }
    const glm::vec3 eye = eng.player_.eye_position();
    float nearest = 1e9f; ++Y.frame;
    for (int i = 0; i < kCount; ++i) {
        auto& B = Y.b[i]; const Point was = B.at;
        B.at = place(i, t, blows);
        glm::vec3 pos(B.at.at.x, eng.rt_.water_level + water_level_off(B.at.at.x, B.at.at.y), B.at.at.y);
        B.away = glm::distance(eye, pos);
        if (!eng.sys<OutdoorSys>().outdoor_out(B.out.on, B.out.set, sailing::out(i, eng.rt_.time_of_day, W.z, eng.wx_cur_.thunder, eng.wx_cur_.snowfall), pos + glm::vec3(0, 8, 0), 11.0f, 3400.0f)) { B.copy.placed = false; std::fill(B.copy.show.begin(), B.copy.show.end(), uint8_t(0)); continue; }
        nearest = std::min(nearest, B.away);
        B.trim = i < kSailing ? trim(B.at, blows, wind) : Trim{};
        // the water under her: four places close by, one from afar (she is smaller than the swell)
        const glm::vec2 a = ahead(B.at.yaw), r = right(B.at.yaw); glm::vec3 want(0.0f);
        auto sea = [&](float x, float z) { const glm::vec2 q = B.at.at + a * x + r * z; return eng.rt_.water_level + water_level_off(q.x, q.y) + eng.sys<WaterSys>().water_swell_height(q.x, q.y) - pos.y; };      // (the open sea: no river to look for)
        // (far ones ask for the water in turns, one frame in four: their heave is a few pixels and eased anyway)
        if (B.set && B.away > 250.0f && dt < 0.1f && (Y.frame + uint32_t(i)) % 4 != 0) want = B.want;
        else if (B.away < 250.0f) {
            const float f = sea(4.6f, 0), s = sea(-4.6f, 0), p = sea(0, -1.7f), q = sea(0, 1.7f);
            want = { 0.25f * (f + s + p + q), std::atan2(f - s, 9.2f), std::atan2(p - q, 3.4f) * 0.55f };
        } else want = { sea(0, 0), 0.0f, 0.0f };
        B.want = want;
        B.lift = B.set && dt < 0.5f ? glm::mix(B.lift, want, 1.0f - std::exp(-dt * 2.6f)) : want;      // (seven tons do not follow every ripple)
        const float full = B.set && dt < 0.5f ? glm::mix(B.full, B.trim.full, 1.0f - std::exp(-dt * 4.0f)) : B.trim.full;
        B.full = full; B.set = true;
        const float k = 2.0f * sailing::kPi / 3600.0f, sway = 0.010f * std::sin(t * k * 731.0f + float(i)) + 0.006f * std::sin(t * k * 1187.0f + 2.0f * float(i));
        glm::mat4 M(1.0f);
        M[0] = glm::vec4(a.x, 0, a.y, 0); M[2] = glm::vec4(r.x, 0, r.y, 0); M[3] = glm::vec4(pos + glm::vec3(0, B.lift.x, 0), 1.0f);
        M = glm::rotate(M, B.lift.y + 0.4f * sway, glm::vec3(0, 0, 1)); M = glm::rotate(M, B.trim.heel * (1.0f + 6.0f * sway) + B.lift.z + sway, glm::vec3(1, 0, 0));
        B.M = M; B.copy.at = pos;
        if (!OutdoorState::fresh(Y.model, B.copy, [&](const OutdoorState::Part& p, CastleMeshGpu& g) {
                if (p.mat == "paint") g.tint = g.fallback = kHull[i];
                if (p.mat == "canvas" || p.mat == "band" || p.mat == "accent") g.tint = g.fallback = kCloth[i];
                if (p.mat == "sail") g.tint = g.fallback = kSail[i];
            })) continue;
        const bool port = full < 0.0f; const float belly = std::clamp(std::abs(full), 0.10f, 1.0f), shake = (1.0f - std::min(std::abs(full) * 1.6f, 1.0f)) * 0.05f * std::sin(t * k * 7000.0f);
        const glm::mat4 boom = glm::rotate(glm::translate(M, kMast), B.trim.boom + shake, glm::vec3(0, 1, 0)) * glm::translate(glm::mat4(1.0f), -kMast);
        const glm::mat4 mainM = boom * glm::scale(glm::mat4(1.0f), glm::vec3(1, 1, belly));
        const glm::mat4 jib = glm::rotate(glm::translate(M, kTack), B.trim.jib + 1.6f * shake, glm::normalize(kHead - kTack)) * glm::translate(glm::mat4(1.0f), -kTack) * glm::scale(glm::mat4(1.0f), glm::vec3(1, 1, belly));
        const glm::mat4 wheel = glm::rotate(glm::translate(M, kWheel), std::clamp(B.at.turn * 14.0f, -1.6f, 1.6f) + 0.10f * std::sin(t * k * 263.0f), glm::vec3(1, 0, 0));
        const bool sails = i < kSailing;
        for (auto& p : Y.model.parts) if (Y.version != Y.model.version) { bool b = false; for (const char* m : { "gel", "paint", "foul", "teak", "sail", "spar", "canvas", "window" }) b = b || p.mat == m; p.big = b || p.glow != glm::vec3(0.0f);
            const std::string& s = p.set; p.role = s == "mainP" ? MainP : s == "mainS" ? MainS : s == "jibP" ? JibP : s == "jibS" ? JibS : s == "boom" ? Boom : s == "wheel" ? Wheel : s == "nav" ? Nav : s == "crew" ? Crew : s == "furl" || s == "chain" || s == "light" ? Moored : Hull; }
        Y.version = Y.model.version;
        for (size_t j = 0; j < Y.model.parts.size(); ++j) {
            const OutdoorState::Part& p = Y.model.parts[j]; const uint8_t s = p.role;
            const bool main = s == MainP || s == MainS, jb = s == JibP || s == JibS;
            if ((main || jb) && (!sails || (s == MainP || s == JibP) != port)) { B.copy.show[j] = 0; continue; }
            if (s == Moored && sails) { B.copy.show[j] = 0; continue; }
            if (B.away > 520.0f && !p.big) { B.copy.show[j] = 0; continue; }      // (rails, wires, ropes: under a pixel from there)
            if (s == Crew && night > 0.6f && !sails) { B.copy.show[j] = 0; continue; }
            OutdoorState::put(Y.model, B.copy, j, s == Boom ? boom : main ? mainM : jb ? jib : s == Wheel ? wheel : M, B.away, s == Nav && !sails ? 0.0f : night);
            if (B.copy.show[j]) eng.outdoor_->draw.push_back(&B.copy.g[j]);
        }
        B.copy.placed = true;
        // the water she parts: a small white roll at each side of the stem, a smooth wake
        if (!sails || dt <= 0.0f || B.away > 320.0f || !gpup::on()) continue;
        const float v = B.at.speed, big = 1.0f + B.away / 90.0f; const glm::vec3 go(a.x * v, 0, a.y * v);
        if (const uint32_t n = gpup::take_rate(B.bow, 260.0f * std::clamp(v - 1.4f, 0.0f, 2.2f), dt)) for (float s : { -1.0f, 1.0f }) {
            gpup::Burst q; q.kind = gpup::Spray; q.count = std::max(1u, n / 2); q.pos = glm::vec3(on(M, { 5.5f, 0, s * 0.30f })); q.pos.y = pos.y + B.lift.x + 0.06f; q.pos_jit = { 0.35f, 0.04f, 0.35f };
            q.vel = go * 0.6f + glm::vec3(r.x, 0, r.y) * (s * 0.7f) + glm::vec3(0, 0.55f, 0); q.vel_jit = 0.30f; q.size = 0.016f * big; q.size_jit = 0.6f; q.life = 0.6f; q.life_jit = 0.3f;
            q.color = glm::vec3(0.86f, 0.92f, 0.95f); q.opacity = 0.6f; q.floor_y = pos.y - 0.4f; gpup::emit(q);
        }
        B.ring += dt * v;
        if (B.ring > 2.6f && B.away < 140.0f) { B.ring = 0.0f; const glm::vec3 p = on(M, { -6.2f, 0, 0 }); eng.sys<WaterSys>().add_water_ripple(p.x, p.z, 0.035f); }
        (void)was;
    }
    eng.sys<OutdoorSys>().outdoor_model(&Y.model, nearest);
}

// What a speedboat meets (vehicles/speedboat.cpp): the hulls near it, as boxes that lie with them.
void YachtsSys::yachts_keep_out(const std::function<void(glm::vec3, glm::vec2, glm::vec2)>& out) const {
    if (!eng.outdoor_ || !eng.outdoor_->yachts) return;
    for (const auto& B : eng.outdoor_->yachts->b) if (B.out.on && B.set) {
        const glm::vec2 a = ahead(B.at.yaw);
        for (float x : { -4.4f, -1.5f, 1.5f, 4.4f }) { const glm::vec2 p = B.at.at + a * x; out(glm::vec3(p.x, B.copy.at.y, p.y), glm::vec2(2.0f), a * B.at.speed); }
    }
}

void YachtsSys::yachts_lamps(glm::vec3 eye, float night) const {
    if (night <= 0.02f || !eng.outdoor_->yachts) return;
    for (int i = 0; i < kCount; ++i) {
        const auto& B = eng.outdoor_->yachts->b[i];
        if (!B.out.on || B.away > 260.0f) continue;
        auto lamp = [&](glm::vec3 p, glm::vec3 c, float reach) { LightIn L; L.pos = on(B.M, p); L.reach = reach; L.size = 0.05f; L.col = c * night; L.falloff = -0.6f; light_list_add(L); };
        if (i < kSailing) { lamp(kPortLamp + glm::vec3(0, 0, -0.12f), { 0.9f, 0.03f, 0.02f }, 7.0f); lamp(kStarLamp + glm::vec3(0, 0, 0.12f), { 0.03f, 0.8f, 0.25f }, 7.0f); lamp(kSternLamp + glm::vec3(-0.1f, 0, 0), { 0.8f, 0.72f, 0.6f }, 8.0f); }
        else { lamp(kMasthead + glm::vec3(0, 0.1f, 0), { 1.6f, 1.45f, 1.2f }, 20.0f); lamp({ -3.0f, 2.05f, 0.0f }, { 1.3f, 0.85f, 0.42f }, 6.0f); }
    }
}
// Seen from afar: red to port, green to starboard, each from right ahead to a little abaft the beam; white astern; an all-round white at anchor.
void YachtsSys::yachts_glows(glm::vec3 eye, float night, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow) const {
    if (night <= 0.05f || !eng.outdoor_->yachts) return;
    for (int i = 0; i < kCount; ++i) {
        const auto& B = eng.outdoor_->yachts->b[i];
        if (!B.out.on || B.away > 3600.0f) continue;
        const glm::vec2 to = glm::normalize(glm::vec2(eye.x, eye.z) - B.at.at + glm::vec2(1e-3f, 0)); const float f = glm::dot(to, ahead(B.at.yaw)), s = glm::dot(to, right(B.at.yaw));
        const float side = std::atan2(s, f) / kDeg;      // (+: she shows us her starboard side)
        if (i >= kSailing) { glow(on(B.M, kMasthead + glm::vec3(0, 0.1f, 0)), 0.075f, 2.2f, 420.0f, glm::vec3(1.5f, 1.36f, 1.12f) * night); continue; }
        const float g = smooth(-3.0f, 1.0f, side) * (1.0f - smooth(110.0f, 116.0f, side)), r = smooth(-3.0f, 1.0f, -side) * (1.0f - smooth(110.0f, 116.0f, -side)), w = smooth(109.0f, 115.0f, std::abs(side));
        if (r > 0.01f) glow(on(B.M, kPortLamp), 0.055f, 2.2f, 300.0f, glm::vec3(1.6f, 0.05f, 0.02f) * (night * r));
        if (g > 0.01f) glow(on(B.M, kStarLamp), 0.055f, 2.2f, 300.0f, glm::vec3(0.05f, 1.3f, 0.42f) * (night * g));
        if (w > 0.01f) glow(on(B.M, kSternLamp), 0.055f, 2.2f, 300.0f, glm::vec3(1.3f, 1.2f, 1.0f) * (night * w));
    }
}

// Two aboard: real people while she is near (the model carries stand-ins from 70 m on), below at night on the anchored ones.
void YachtsSys::yachts_people(npc::View* v) const {
    if (!eng.outdoor_->yachts) return;
    const float night = eng.sys<OutdoorSys>().outdoor_night();
    for (int i = 0; i < kCount; ++i) {
        const auto& B = eng.outdoor_->yachts->b[i];
        if (!B.out.on || !B.copy.placed || B.away >= 70.0f || (i >= kSailing && night > 0.6f)) continue;
        for (int k = 0; k < 2; ++k) {
            npc::View& q = v[2 * i + k];
            q.hidden = false; q.pose = npc::Pose::Sit; q.style = k ? 0 : npc::kStyleOperator;
            q.look = uint8_t((int(npc::Dress::Civilian) << 4) | ((3 * i + 5 * k + 1) & 7));
            q.pos = on(B.M, k ? kGuest : kHelm); q.yaw = B.at.yaw + (k ? 0.5f * sailing::kPi : 0.0f); q.aim = q.pos;
        }
    }
}
int YachtsSys::yachts_hands(int n, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const {
    if (!eng.outdoor_->yachts) return 0;
    const int i = n / 2; const auto& B = eng.outdoor_->yachts->b[i]; const glm::mat3 R(B.M);
    look = on(B.M, n % 2 ? glm::vec3(12.0f, 2.2f, 14.0f) : glm::vec3(40.0f, 3.0f, (i & 1) ? 6.0f : -6.0f));
    if (n % 2 || i >= kSailing) return 0;
    const float a = std::clamp(B.at.turn * 6.0f, -0.4f, 0.4f);      // (the hands go a little with the wheel and take it over)
    for (int h = 0; h < 2; ++h) {
        const float q = (h ? 1.0f : -1.0f) * 1.05f + a;
        grip[h] = on(B.M, kWheel + 0.46f * glm::vec3(0.0f, std::cos(q), std::sin(q)));
        fingers[h] = glm::normalize(R * glm::vec3(0.75f, 0.35f, h ? -0.35f : 0.35f)); palm[h] = glm::normalize(R * glm::vec3(0.35f, -0.8f, h ? -0.4f : 0.4f));
    }
    return 3;
}
void YachtsSys::yachts_destroy() {
    if (!eng.outdoor_->yachts) return;
    eng.sys<OutdoorSys>().outdoor_model_free(&eng.outdoor_->yachts->model);
    delete eng.outdoor_->yachts; eng.outdoor_->yachts = nullptr;
}
} // namespace vibe
