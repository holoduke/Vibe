// MALLARDS on the lake and the calm reaches of the rivers (2026-12-27). The rules: engine/ducks.h; the models: tools/outdoor/make_ducks.py
// (levels/city/outdoor/ducks.mesh), read when a family is near and given back after the last has left (places/outdoor.cpp).
//   VIBE_NO_DUCKS=1              none
//   VIBE_LOG_DUCKS=1             every 2 s which families are near, where, how far, and what a step costs
//   VIBE_TEST_DUCKS_SCARE=<frame> as if a shot were heard at that frame
//   VIBE_TEST_DUCKS=<m>[,<deg>[,1]] (1: not a family with young) the camera beside the nearest family, m metres from its first bird and 0.3 m a metre over it, not feared
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/outdoor.h"
#include "engine/ducks.h"
#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/water_course.h"
#include "engine/audio.h"
#include "engine/world_sound.h"
#include "../../../../shaders/bruna_lake.glsl"
#include <chrono>
#include <filesystem>

namespace vibe {
struct VulkanEngine::OutdoorState::Ducks {
    Model model;
    Copy c[ducks::kFamilies][ducks::kMost];
    ducks::World world;
    struct Parts { std::vector<size_t> body, head, fold, left, right; } parts[3];
    bool frozen = false; uint32_t version = 0; float idle = 1e9f, wait = 2.0f, call = 6.0f, log = 0.0f, us = 0.0f; int n = 0, clips = 0;
    std::vector<glm::vec3> feared;
};
namespace {
// (feathers are cloth, the drake's head shines)
const OutdoorMat kMats[] = { { "back", -75, { 0.115f, 0.090f, 0.070f } }, { "grey", -75, { 0.36f, 0.35f, 0.33f } }, { "pale", -75, { 0.50f, 0.48f, 0.44f } }, { "wing", -75, { 0.200f, 0.172f, 0.145f } }, { "breast", -75, { 0.100f, 0.040f, 0.022f } },
    { "white", -75, { 0.66f, 0.65f, 0.61f } }, { "black", -75, { 0.016f, 0.017f, 0.017f } }, { "green", -74, { 0.006f, 0.062f, 0.030f } }, { "green2", -74, { 0.008f, 0.050f, 0.040f } }, { "blue", -74, { 0.025f, 0.050f, 0.24f } },
    { "hen1", -75, { 0.200f, 0.135f, 0.082f } }, { "hen2", -75, { 0.140f, 0.092f, 0.056f } }, { "hen3", -75, { 0.265f, 0.190f, 0.120f } }, { "down1", -75, { 0.56f, 0.42f, 0.115f } }, { "down2", -75, { 0.105f, 0.075f, 0.040f } },
    { "bill", -74, { 0.44f, 0.36f, 0.045f } }, { "bill2", -74, { 0.36f, 0.155f, 0.040f } }, { "foot", -74, { 0.52f, 0.17f, 0.025f } }, { "eye", -4, { 0.010f, 0.008f, 0.006f } } };
constexpr glm::vec3 kNeck{ 0.125f, 0.045f, 0.0f }, kWing{ 0.0f, 0.078f, 0.070f };      // (tools/outdoor/make_ducks.py; the wing's root to starboard)
const bool g_off = std::getenv("VIBE_NO_DUCKS") != nullptr;      // VIBE_NO_DUCKS=1: none (places/ducks.cpp)
}  // namespace

void TownLifeSys::ducks_noise(glm::vec3 at, float reach) { if (eng.outdoor_ && eng.outdoor_->ducks) eng.outdoor_->ducks->world.scare(at, reach); }

void TownLifeSys::ducks_tick(float dt) {
    if (g_off || !eng.rt_.water_enabled) return;
    namespace dk = ducks;
    if (!eng.outdoor_->ducks) eng.outdoor_->ducks = new OutdoorState::Ducks{ { "assets/outdoor/ducks.mesh", kMats, int(std::size(kMats)), 175.0f, 240.0f } };
    OutdoorState::Ducks& S = *eng.outdoor_->ducks;
    if ((S.wait -= dt) > 0.0f) return;      // (the rivers are laid first)
    using Clock = std::chrono::steady_clock; const auto t0 = Clock::now();
    const float wl = eng.rt_.water_level, t = eng.anim_time_;
    // (winter: the lake and the old river freeze, only running streams stay open - core/game_loop.cpp `frozen`; they live elsewhere then)
    if (const bool frozen = eng.season_w_[3] > 0.6f; frozen != S.frozen) { S.frozen = frozen; S.world = {}; }
    const auto water = [&](glm::vec2 p) {
        dk::Water w; const bool lake = volcano::lake::brunaLakeZone(p); if (lake && S.frozen) return w;
        float river = 1e9f;
        if (!lake) {
            const wc::At A = wc::at(wc::stream(wl), p);
            if (A.on && A.big && A.dist < wc::wet_reach(A)) { river = 0.0f; w.flow = wc::flow_speed(A); if (A.foot > 0.05f || A.relief < 0.5f) w.flow += 2.0f; }
            else if (!S.frozen && world_river_distance(p.x, p.y) < 2.0f) { river = 0.0f; w.flow = 0.55f; }
        }
        if (!lake && river > 0.0f) return w;
        w.y = eng.sys<WaterSys>().water_surface_drawn(p.x, p.y); w.deep = w.y - eng.sample_terrain_height(p.x, p.y);
        return w;
    };
    const auto ground = [&](glm::vec2 p) { return std::max(eng.sys<CarGroundSys>().people_ground(p.x, p.y), wl); };
    const glm::vec3 eye = eng.sys<CarCrashSys>().cam_eye();
    static const char* test = std::getenv("VIBE_TEST_DUCKS");      // VIBE_TEST_DUCKS=<m>[,<deg>]: the camera m metres from the nearest ducks (places/ducks.cpp)
    S.feared.clear();
    if (!test) S.feared.push_back(eng.player_.position);
    if (eng.mp_) for (const MpAvatar& a : eng.mp_->avatars) if (a.id && a.dying_t < 0.0f) S.feared.push_back({ a.st.px, a.st.py - 0.9f, a.st.pz });
    // (townspeople do not count: ducks are used to walkers on the bank)
    // (only those who are near a family: the rest is left out at once)
    std::erase_if(S.feared, [&](const glm::vec3& p) { for (const auto& L : S.world.live) if (L.on && glm::distance(glm::vec2(p.x, p.z), L.home + L.off) < L.r + 25.0f) return false; return true; });
    if (static const char* sc = std::getenv("VIBE_TEST_DUCKS_SCARE"); sc && uint64_t(std::atoll(sc)) == eng.frame_number_) S.world.scare(eye, 200.0f);      // VIBE_TEST_DUCKS_SCARE=<frame>: a shot is heard then (places/ducks.cpp)
    S.world.step(std::min(dt, 0.1f), t, eye, S.feared, water, ground);

    float nearest = 1e9f; const float night = eng.sys<OutdoorSys>().outdoor_night(); bool any = false;
    for (int f = 0; f < dk::kFamilies; ++f) {
        dk::Live& L = S.world.live[f];
        for (int i = 0; i < dk::kMost; ++i) {
            OutdoorState::Copy& c = S.c[f][i]; const dk::Bird& b = L.b[i];
            if (!L.on || i >= L.f.count || !b.on) { c.placed = false; continue; }
            any = true; const float away = glm::distance(b.at, eye); nearest = std::min(nearest, away);
            if (!S.model.made || !OutdoorState::fresh(S.model, c, {})) continue;
            if (S.version != S.model.version) {
                S.version = S.model.version; for (auto& p : S.parts) p = {};
                for (size_t j = 0; j < S.model.parts.size(); ++j) if (const std::string& n = S.model.parts[j].set; n.size() == 2) { auto& p = S.parts[n[1] - '0']; (n[0] == 'b' ? p.body : n[0] == 'h' ? p.head : n[0] == 'f' ? p.fold : n[0] == 'l' ? p.left : p.right).push_back(j); }
            }
            const float size = b.size * (b.flying ? 1.0f : 1.0f - sailing::smooth(dk::kIn - 25.0f, dk::kIn + 20.0f, away)); if (size < 0.03f) { c.placed = false; continue; }
            const glm::vec2 a = sailing::ahead(b.yaw), r = sailing::right(b.yaw); glm::mat4 M(1.0f);
            M[0] = glm::vec4(a.x, 0, a.y, 0); M[2] = glm::vec4(r.x, 0, r.y, 0); M[3] = glm::vec4(b.at, 1);
            M = glm::scale(glm::rotate(glm::rotate(M, b.pitch, glm::vec3(0, 0, 1)), b.roll, glm::vec3(1, 0, 0)), glm::vec3(size));
            const glm::mat4 H = glm::translate(glm::rotate(glm::rotate(glm::translate(M, kNeck), -b.head_yaw, glm::vec3(0, 1, 0)), b.head_pitch, glm::vec3(0, 0, 1)), -kNeck);
            const auto draw = [&](const std::vector<size_t>& list, const glm::mat4& T) { for (size_t j : list) { OutdoorState::put(S.model, c, j, T, away, night); eng.outdoor_->draw.push_back(&c.g[j]); } };
            const auto& P = S.parts[b.sort];
            draw(P.body, M); draw(P.head, H);
            if (b.flying) {
                const auto wing = [&](float side) { const glm::vec3 root(kWing.x, kWing.y, side * kWing.z); return glm::rotate(glm::translate(M, root), -side * b.flap, glm::vec3(1, 0, 0)); };
                draw(P.left, wing(-1.0f)); draw(P.right, wing(1.0f));
            } else draw(P.fold, M);
            c.placed = true;
        }
        // rings where the first one swims, spray where they run up from the water
        if (L.on && L.away < 0 && nearest < 45.0f && (L.ring += dt) > 1.5f) { L.ring = 0; const int i = int(t * 0.6f) % L.f.count; eng.sys<WaterSys>().add_water_ripple(L.b[i].at.x, L.b[i].at.z, L.f.sort[i] == dk::Duckling ? 0.004f : 0.008f); }
        if (L.on && L.away >= 0 && L.away < 1.0f && (L.ring += dt) > 0.12f) { L.ring = 0; const int i = int(L.away * 17.0f) % L.f.count; eng.sys<WaterSys>().add_water_ripple(L.b[i].at.x, L.b[i].at.z, 0.014f); }
    }
    // a call now and then of who is near, and a loud one as they fly up (assets/sounds/duck_quack.wav, made for the game)
    if (eng.audio_ && eng.world_sound_ && any && nearest < 90.0f) {
        if (!S.clips) { std::error_code ec; S.clips = std::filesystem::exists("assets/sounds/duck_quack.wav", ec) ? 1 : -1; if (S.clips > 0) eng.audio_->load_clip(ClipID::DuckQuack, "assets/sounds/duck_quack.wav"); }
        if ((S.call -= dt) <= 0.0f || S.world.flew) {
            S.call = 14.0f + 26.0f * dk::hash(int(t * 10.0f), 3, 1); glm::vec3 at = S.world.flew_at; float d = 1e9f;
            if (!S.world.flew) for (const auto& L : S.world.live) if (L.on && L.away < 0) for (int i = 0; i < L.f.count; ++i) if (L.f.sort[i] == dk::Hen) if (const float e = glm::distance(L.b[i].at, eye); e < d) { d = e; at = L.b[i].at; }
            if (S.clips > 0 && (S.world.flew || d < 90.0f) && (S.world.flew || night < 0.5f)) eng.world_sound_->play_at(ClipID::DuckQuack, at, S.world.flew ? 0.55f : 0.28f, 0.07f, 0.2f);
        }
    }
    S.idle = any ? 0.0f : S.idle + dt;
    eng.sys<OutdoorSys>().outdoor_model(&S.model, any ? nearest : S.idle < 20.0f ? 200.0f : 1e9f);

    if (test) {
        float m = 3.0f, deg = 60.0f; int grown = 0; std::sscanf(test, "%f,%f,%d", &m, &deg, &grown); const dk::Live* best = nullptr; float bd = 1e9f;
        for (const auto& L : S.world.live) if (L.on && L.b[0].on && !(grown && L.f.young)) if (const float d = glm::distance(L.b[0].at, eye); d < bd) { bd = d; best = &L; }
        if (best) {
            glm::vec3 mid(0); const int few = std::min(3, best->f.count); for (int i = 0; i < few; ++i) mid += best->b[i].at / float(few);
            const float a = glm::radians(deg); const glm::vec3 at = mid + m * glm::vec3(std::cos(a), 0.3f, std::sin(a)); if (best->away < 0) eng.player_.position += at - eng.player_.eye_position(); eng.player_.velocity = glm::vec3(0.0f); OutdoorState::look_at(eng.player_, mid + glm::vec3(0, 0.08f, 0));
        }
    }
    static const bool lg = std::getenv("VIBE_LOG_DUCKS") != nullptr;      // VIBE_LOG_DUCKS=1: the families near, every 2 s
    if (!lg) return;
    S.us += std::chrono::duration<float, std::micro>(Clock::now() - t0).count(); ++S.n;
    if ((S.log += dt) < 2.0f) return;
    log::infof("[ducks] %.0f us a frame", double(S.us / float(S.n))); S.log = S.us = 0; S.n = 0;
    for (const auto& L : S.world.live) if (L.on) log::infof("[ducks]   %d%s at (%.1f, %.2f, %.1f), round %.0f m, swum %.1f m, alarm %.1f, away %.1f, %.0f m off", L.f.count, L.f.young ? " with young" : "", double(L.b[0].at.x), double(L.b[0].at.y), double(L.b[0].at.z), double(L.r), double(glm::length(L.off)), double(L.alarm), double(L.away), double(glm::distance(L.b[0].at, eye)));
}
void TownLifeSys::ducks_destroy() {
    if (!eng.outdoor_->ducks) return;
    eng.sys<OutdoorSys>().outdoor_model_free(&eng.outdoor_->ducks->model); delete eng.outdoor_->ducks; eng.outdoor_->ducks = nullptr;
}
}  // namespace vibe
