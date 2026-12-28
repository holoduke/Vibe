// THE NUCLEAR POWER STATION's behaviour in the game (2026-12-06; a place package since 2026-12-09). The station itself
// - its model, the far model its author made, colliders, floodlights, the lamps under roofs, roofs, the paving as a
// pad, its materials - is DATA: levels/city/places/power_station/ (place.pkg; made by tools/power/make_station.py),
// streamed by the one loader of all packages (package_stream.cpp). Where it stands: the place `power_station` of
// levels/city/world/home.places (its terrace) and engine/power_station.h; its road: engine/highway.cpp build_power_road;
// its gate's booms: gates.cpp; the lines that leave it: power_lines.cpp.
//
// What is left here is found by the place's id:
//   power_init         at start-up, from the package's sidecar: the cooling towers' mouths (`tower`), the aviation
//                      lights (`beacon`), the gate, the line gantry
//   power_poll         the lines' nearest wires (power_lines.cpp)
//   power_fx           (fx.cpp render_fx) the steam over the cooling towers - a few slow volumes of the fx
//                      pass, rising and widening, a closed form of the time -, the aviation lights' glow
//                      from far, and the lines' wires (power_lines.cpp)
// Its people are the NPC world's: the package's station.nav is an added site (npc_world.cpp); its "guard" spots
// are soldiers with rifles, as at the airfield's gate.
// kPMats / power_dress below dress the LINES' towers (levels/city/power/pylons.mesh); the station's materials are its manifest's.
//
// Hooks: VIBE_NO_POWER=1 (no road, lines, steam, people; the model goes with VIBE_NO_PLACE=power_station),
// VIBE_LOG_POWER=1 (the lines' towers, what the wires cost; the station's streaming: VIBE_LOG_PLACE=power_station),
// VIBE_NO_POWER_STEAM=1. (The far model from close by: VIBE_PLACE_LOD=power_station:1.)
#include "engine/vk_engine/internal.h"
#include "power_station_city.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/resource.h"
#include "engine/place_package.h"
#include "engine/world_places.h"
#include "engine/vk_engine/state/power.h"
#include "engine/power_station.h"
#include "engine/log.h"
#include "engine/globe.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace vibe {

namespace {
constexpr float kIn = 1500.0f, kOut = 1900.0f;
bool p_off() { static const bool off = std::getenv("VIBE_NO_POWER") != nullptr; return off; }      // VIBE_NO_POWER=1: no power station, no road to it, no power lines (the terrace stays)
bool p_log() { static const bool on = std::getenv("VIBE_LOG_POWER") != nullptr; return on; }       // VIBE_LOG_POWER=1: the station's streaming, the lines' towers and spans, what the wires cost a frame

}  // namespace



void PowerStationCity::power_init() {
    if (p_off() || eng.power_) return;
    eng.power_ = new PowerState();
    PowerState& P = *eng.power_;
    P.base = places::home().origin("power_station");      // (levels/city/world/home.places)
    const glm::vec3 b = P.base;
    place_package::records();     // (the packages are mounted: pkg:power_station/)
    const res::Blob blob = res::read("pkg:power_station/station.col");
    if (!blob.ok) log::warnf("[power] the package power_station has no station.col - no steam, no aviation lights (blender -b --python tools/power/make_station.py)");
    else {
        const std::string_view t = blob.text();
        for (size_t a = 0; a < t.size();) {
            size_t e = t.find('\n', a);
            if (e == std::string_view::npos) e = t.size();
            const std::string ln(t.substr(a, e - a));
            a = e + 1;
            const char* line = ln.c_str();
            glm::vec3 p; float r = 0.0f, u = 0.0f;
            if (std::sscanf(line, "beacon %f %f %f", &p.x, &p.y, &p.z) == 3) P.beacons.push_back(b + p);
            else if (std::sscanf(line, "tower %f %f %f %f %f", &p.x, &p.y, &p.z, &r, &u) == 5) P.towers.push_back({ b + p, r, u });
            else if (std::sscanf(line, "gate %f %f %f", &p.x, &p.y, &p.z) == 3) P.gate = b + p;
            else if (std::sscanf(line, "line %f %f %f", &p.x, &p.y, &p.z) == 3) P.line_at = b + p;
        }
        P.col_ok = true;
        log::infof("[power] the station at (%.0f, %.0f, %.0f): %zu aviation lights, %zu cooling towers, the gate at (%.0f, %.0f) (the place itself is the package power_station)",
                   b.x, b.y, b.z, P.beacons.size(), P.towers.size(), double(P.gate.x), double(P.gate.z));
    }
    eng.sys<RoadFurnitureSys>().power_lines_init();
      // (the lines' towers and spans from the level's file: numbers, colliders - power_lines.cpp)
}

void PowerStationCity::power_poll() {
    if (!eng.power_) return;
    PowerState& P = *eng.power_;
    for (auto it = P.retired.begin(); it != P.retired.end();) {
        if (--it->first > 0) { ++it; continue; }
        eng.sys<PackagesSys>().destroy_mesh_parts(it->second);
        it = P.retired.erase(it);
    }
    if (!eng.scene_desc_set_) return;
    eng.sys<RoadFurnitureSys>().power_lines_poll();
}

void PowerStationCity::power_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (!eng.power_ || !globe::current().home) return;
    const PowerState& P = *eng.power_;
    for (const PowerState::Near& n : P.near_spans) for (const CastleMeshGpu& p : n.part) out.push_back(&p);      // (the nearest spans' wires as tubes: power_lines.cpp)
}

void PowerStationCity::power_lamps_near(glm::vec3 eye, float reach, std::vector<glm::vec3>& out) const {
    if (!eng.power_ || !globe::current().home) return;
    const PowerState& P = *eng.power_;
    for (const glm::vec3& p : P.line_lamps) if (glm::distance(p, eye) < reach) out.push_back(p);
}

// (fx.cpp render_fx) The steam, the aviation lights from far, the wires.
//   glow(c, r_world, min px, far m, tint)   a lamp's glow (fx.cpp point_glow)
//   wire(points, half widths, alphas, tint) centreline for the display-resolution pass (power_wire.vert)
//   steam(c, r, squash, age, seed, density, fade, scroll)   a volume of the fx pass (fx_volume.frag kind 3)
void PowerStationCity::power_fx(glm::vec3 eye, float night, float now, float px_ang,
                            const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow,
                            const std::function<void(const std::vector<glm::vec3>&, const std::vector<float>&, const std::vector<float>&, glm::vec3)>& wire,
                            const std::function<void(glm::vec3, float, float, float, float, float, float, float)>& steam) {
    if (!eng.power_ || !globe::current().home) return;
    PowerState& P = *eng.power_;
    eng.sys<RoadFurnitureSys>().power_lines_fx(eye, night, now, px_ang, glow, wire);
    if (!P.col_ok) return;
    const float d_site = glm::distance(eye, P.base);
    if (d_site > 14000.0f) return;
    // THE AVIATION LIGHTS: steady red on the towers' mouths and waists, the stack, the domes. From far they are
    // points (their brightness falls with the square of the distance beyond 500 m): what marks the place at night.
    const float kb = glm::mix(0.05f, 1.0f, night);
    const size_t stride = d_site > 2500.0f ? 2 : 1;      // (from far: every other one - they merge anyway)
    for (size_t i = 0; i < P.beacons.size(); i += stride) {
        const glm::vec3& p = P.beacons[i];
        const float d = glm::distance(p, eye);
        if (d < 25.0f) continue;
        glow(p, glm::mix(0.5f, 1.5f, night), 2.2f, 500.0f, glm::vec3(1.0f, 0.06f, 0.03f) * (2.2f * kb * float(stride)));
        if (d < 900.0f && night > 0.2f) glow(p, glm::mix(0.15f, 0.45f, night), 0.66f, 500.0f, glm::vec3(1.0f, 0.35f, 0.25f) * (4.0f * kb));
    }
    // THE STEAM: over each cooling tower a column of kPuffs slow volumes. Puff k is born at the mouth every
    // kLife / kPuffs seconds, rises (fast at first, slower as it cools), widens, leans with the wind and thins
    // out - all a closed form of the time, no state. One tower's plume is 500 m high.
    static const bool no_steam = std::getenv("VIBE_NO_POWER_STEAM") != nullptr;      // VIBE_NO_POWER_STEAM=1: no steam over the power station's cooling towers
    if (no_steam) return;
    constexpr int kPuffs = 14;
    constexpr float kLife = 100.0f;
    const glm::vec3 wind(0.82f, 0.0f, 0.57f);      // (it drifts out over the sea)
    for (size_t ti = 0; ti < P.towers.size(); ++ti) {
        const PowerState::Tower& T = P.towers[ti];
        for (int k = 0; k < kPuffs; ++k) {
            const float u = glm::fract(now / kLife + float(k) / float(kPuffs) + 0.37f * float(ti));
            const float age = u * kLife;
            // ONE BODY, NOT A STACK OF BALLS (2026-12-07): the volumes overlap all the way up - a puff is never
            // further from the next than half its own radius (it rises slowly at the mouth, where it is small, and
            // faster as it widens) -, each is soft to its rim (fx_volume.frag kind 3) and they thin out toward the top.
            const float rise = 440.0f * (0.45f * u + 0.55f * u * u);      // (a column 440 m high on a calm day: it stands over the hills between it and the airfield)
            // Confine the base of the column to the mouth. The plume can
            // widen and drift only once its lower edge clears the rim.
            const float free = glm::smoothstep(0.35f * T.r, 2.4f * T.r, rise);
            const float width = glm::mix(0.72f, 1.3f + 2.7f * u, free);
            const float r = T.r * width * (0.94f + 0.12f * glm::fract(float(k) * 0.618f + float(ti) * 0.31f));
            const glm::vec3 c = T.foot + glm::vec3(0.0f, T.h + rise, 0.0f) + wind * (free * (200.0f * u * u + 20.0f * u));
            const float fade = glm::smoothstep(0.0f, 0.03f, u) * (1.0f - glm::smoothstep(0.6f, 1.0f, u));
            const float seed = 11.0f + 7.3f * float(ti) + 3.1f * float((int(std::floor(now / kLife + float(k) / float(kPuffs) + 0.37f * float(ti))) * 7 + k * 13) % 97);
            (void)age;
            steam(c, r, 0.95f, night, seed, glm::mix(1.9f, 0.6f, u), fade, u * kLife * 0.12f);      // (the "age" a steam volume is given is how much it is night: its light)
        }
    }
}

void PowerStationCity::power_destroy() {
    if (!eng.power_) return;
    for (auto& r : eng.power_->retired) eng.sys<PackagesSys>().destroy_mesh_parts(r.second);
    for (auto& n : eng.power_->near_spans) eng.sys<PackagesSys>().destroy_mesh_parts(n.part);
    delete eng.power_;
    eng.power_ = nullptr;
}

}  // namespace vibe
