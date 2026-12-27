#pragma once
// What the files of the cars share (jeep.cpp and vehicles/car_*.cpp, traffic_cars.cpp, police_cars.cpp; cut out of jeep.cpp on
// 2026-12-26, line for line): their includes, and the small helpers and settings more than one of them uses. For those files only.

#include "game/showcase_drive.h"
#include "engine/rolling_tyre.h"
#include "engine/road_rock.h"
#include "engine/startup_cache.h"
#include "engine/startup_jobs.h"
#include "game/mesh_pack.h"
#include "game/partition_mesh.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/roadside_props.h"
#include "game/resume.h"
#include "game/wanted.h"
#include "engine/race_seat.h"
#include "engine/race_field.h"
#include "engine/vehicle_pose.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/road_walk.h"
#include "engine/vk_engine/ui/hud_style.h"
#include "anim/character_animator.h"
#include "engine/loader.h"
#include "engine/traction.h"
#include "engine/mesh_lod.h"
#include "engine/packed_mesh.h"
#include "engine/vehicle_stream_rule.h"
#include "engine/vk_engine/state/part_blas.h"
#include "engine/cpu_prof.h"
#include "engine/jobs.h"
#include "engine/vk_engine/hud_mode.h"
#include "engine/highway.h"
#include "engine/audio.h"
#include "engine/world_sound.h"
#include "engine/sound_space.h"
#include "engine/net/net.h"
#include "engine/net/crash_sync.h"
#include "engine/terrain.h"
#include "engine/globe.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/siren_synth.h"
#include "engine/gpu_particles.h"
#include "engine/tyre_synth.h"
#include "engine/vk_engine/state/car_traffic.h"
#include "engine/car_tilt_net.h"
#include "engine/car_crashfx.h"
#include "engine/car_engine.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/scree.h"
#include "engine/car_hub.h"
#include "engine/car_plate.h"
#include "engine/platform_carry.h"
#include "npc/car_level.h"
#include "npc/car_body.h"
#include "engine/vk_engine/state/car_damage.h"
#include "engine/vk_engine/state/medic.h"
#include "engine/vk_engine/state/quarry.h"
#include "engine/vk_engine/state/works.h"      // (2026-12-05: the road works' vehicles and the recovery trucks can be taken)
#include "engine/vk_engine/state/regions.h"      // ground patches for the current car and the next one
#include "engine/car_damage.h"
#include "engine/car_inner_parts.h"
#include "engine/car_underbody.h"
#include "engine/car_door.h"
#include "engine/mesh_split.h"
#include "npc/car_kinds.h"
#include "npc/car_pool.h"                // (a parked car that drives off keeps its model)
#include "engine/car_crash.h"
#include "npc/car_handling.h"
#include "engine/tyre_brush.h"
#include "engine/tyre_mark.h"
#include "engine/northbank_cars.h"
#include "engine/car_colours.h"
#include "engine/coastal_vans.h"
#include "engine/northbank_surface.h"
#include "engine/volcano.h"
#include "engine/bruna_parking.h"
#include "engine/ramp_wall.h"
#include "engine/driving_wheel.h"
namespace vibe { bool circuit_driver_controls(); }
#include "engine/car_steering.h"
#include "engine/banger.h"                  // (the banger's race number and where bangers stand)
#include "npc/car_ride.h"
#include "npc/car_slide.h"
#include "npc/medic.h"
#include "npc/quarry.h"
#include "npc/vehicle_space.h"
#include "npc/works.h"
#include "engine/machine_drive.h"           // (2026-12-05: the roller's articulated front half, a third axle drawn - the machines as cars)
#include "engine/world_places.h"            // (the airfield's origin: its vehicles' places)
#include "engine/airfield.h"                // (airfield::kOriginX ...: the same)
#include "engine/spotting.h"                // (the spotters' viewpoint: its parked cars)

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <GLFW/glfw3.h>
#include "engine/vk_engine/state/spacejets.h"

#include <algorithm>
#include <map>
#include <chrono>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include "engine/vk_engine/player/animlab.h"
#include "engine/fn_part.h"
#include <future>
#include <sstream>
#include <string>

namespace vibe {
namespace jeep_shared {
inline glm::mat4 crash_tilt_m(const std::unordered_map<const void*, CarTilt>& m, const void* car);      // (crashes round 5; below cars_collide)


// The tyres of the cars that are heard (car_audio_tick): each one's source, by the car; the clip (0 not asked for, 1 there, -1 none).
inline std::unordered_map<const void*, uint32_t> g_roll;
using CarGroups = std::vector<game::MeshGroup>;
inline std::map<std::string,std::future<CarGroups>> g_car_reads;
inline double g_car_read_wait = 0;
inline bool g_car_tune_old = false;            // VIBE_CAR_TUNE=old: the handling before 2026-11-27 (init_jeep)


// THE KINDS OF CAR (npc/car_kinds.h): the kind a model folder is (-1: none of them - the jeep),
// and the first loaded car of a kind (the model the NPC pool and taken cars copy).
inline int dir_kind(const std::string& dir) {
    if (dir==npc::kMilitaryDir) return npc::kMilitaryModel;
    if (dir==npc::kArmourDir) return npc::kArmourModel;
    const std::string leaf = dir.substr(dir.find_last_of("/\\") + 1);
    for (int k = 0; k < npc::kCarKinds; ++k) if (leaf == npc::kCarKind[k].dir) return k;
    if (leaf == npc::kMuscleDir) return npc::kMuscle;      // (shown only: a saloon to the NPC engine and the wire - npc/car_kinds.h)
    if (leaf == npc::kJeepDir) return npc::kJeep;          // (2026-12-05: the players' jeep and a third of the SUVs - shown only, an SUV on the wire)
    if (leaf == npc::kTowDir) return npc::kTow;            // (2026-12-05: the depot's recovery trucks - shown only, a truck on the wire)
    if (leaf == npc::kRollerDir) return npc::kRoller;      // (2026-12-05: the road works' rollers - their own wire kind, net_state.h 40)
    if (leaf == npc::kPoliceDir) return npc::kPoliceCar;   // (2026-12-10: the police cars' model - shown only, never a players' car)
    return npc::road_model(leaf);
}
template <class C> C* kind_model(const std::vector<C*>& all, int k) {
    for (C* c : all) if (dir_kind(c->dir) == k) return c;
    for (C* c : all) if (dir_kind(c->dir) >= 0) return c;      // (a kind that did not load: another one)
    return all.empty() ? nullptr : all.back();
}

// How far the eye is from a car for getting in: from the nearest point of its middle line a metre up (between
// its axles less 0.6 m) - a long vehicle, the bus or a lorry, is reached anywhere along its side (2026-12-01).
template <class C> float car_reach(const C& c, glm::vec3 eye) {
    const glm::mat4& B = c.st.body;
    const float hl = std::max(0.0f, 0.5f * std::abs(c.wheel_pos[2].z - c.wheel_pos[0].z) - 0.6f);
    const glm::vec3 a = glm::vec3(B * glm::vec4(0.0f, 1.0f, -hl, 1.0f)), b = glm::vec3(B * glm::vec4(0.0f, 1.0f, hl, 1.0f));
    const float u = glm::clamp(glm::dot(eye - a, b - a) / std::max(glm::dot(b - a, b - a), 1e-4f), 0.0f, 1.0f);
    return glm::distance(eye, a + (b - a) * u);
}
inline float rnd01() { static uint32_t s = 0x9E3779B9u; s = s * 1664525u + 1013904223u; return float(s >> 8) / 16777216.0f; }


// (the players' cars that stand in the hill track's pull-out: init_jeep, jeep_tick "THE HILL TRACK'S CARS")
inline std::vector<const void*> g_hill_cars;
inline void* g_tow_model = nullptr;      // (2026-12-05: the recovery truck's model, a JeepState - not a players' car; init_jeep)
#define TOW_MODEL (static_cast<JeepState*>(g_tow_model))
// (2026-12-05, "drive all cars": the road works' roller's model - not a players' car, as the recovery truck; and where the
//  airfield's vehicles stand - levels/city/airfield/vehicles.spots, x z yaw by the airfield's origin: init_jeep, jeep_tick)
inline void* g_roller_model = nullptr;
#define ROLLER_MODEL (static_cast<JeepState*>(g_roller_model))
// (2026-12-10: the police car's model - assets/police, tools/police/make_police.py: not a players' car; only the NPC pool's copies are drawn)
inline void* g_police_model = nullptr;
inline void* g_reserve[2]{};
inline int police_model_kind(uint8_t look) {
    const int k=npc::response_model(look);
    return k!=npc::kPoliceCar && g_reserve[k-npc::kMilitaryModel] ? k : npc::kPoliceCar;
}
#define POLICE_MODEL (static_cast<JeepState*>(g_police_model))
inline std::vector<std::pair<const void*, glm::vec3>> g_spot_cars;
// The hill track as a test drive's route (VIBE_TEST_DRIVE=hill): its points, w = the speed to hold there (8 m/s, 5 in its tight bends).
inline bool hill_route(std::vector<glm::vec4>& route) {
    const int li = highway::hill_track_line();
    if (li < 0) return false;
    const std::vector<glm::vec3>& P = highway::line_points(li);
    route.clear();
    for (size_t i = 0; i < P.size(); ++i) {
        float v = 8.0f;
        if (i >= 3 && i + 3 < P.size()) {
            const glm::vec2 a = glm::normalize(glm::vec2(P[i].x - P[i - 3].x, P[i].z - P[i - 3].z)), b = glm::normalize(glm::vec2(P[i + 3].x - P[i].x, P[i + 3].z - P[i].z));
            if (glm::dot(a, b) < 0.96f) v = 5.0f;
        }
        route.push_back(glm::vec4(P[i], v));
    }
    return route.size() >= 4;
}
// [roads 2026-12-05] A stretch of one road line as a test drive's route, needing no traffic (VIBE_TEST_DRIVE=line:<line>:<from>:<to>[:<m/s>],
// metres along the line as highway::point_on counts them; <to> below <from> drives it the other way - a ramp of the
// interchange whose points run against its traffic). The car is put on its first point and holds <m/s> (default 25).
// (legs one after another without a stop: "line:3:70000:70420/2:40000:40150" - a ramp and the road it runs into)
inline bool line_route(const std::string& spec, std::vector<glm::vec4>& route) {
    if (spec.rfind("line:", 0) != 0) return false;
    route.clear();
    size_t at = 5;
    while (at < spec.size()) {
        const size_t slash = spec.find('/', at);
        const std::string leg = spec.substr(at, slash == std::string::npos ? std::string::npos : slash - at);
        int li = -1; float s0 = 0.0f, s1 = 0.0f, v = 25.0f;
        if (std::sscanf(leg.c_str(), "%d:%f:%f:%f", &li, &s0, &s1, &v) < 3) return false;
        const float dir = s1 >= s0 ? 1.0f : -1.0f;
        for (float s = s0; dir * (s1 - s) >= 0.0f; s += 3.0f * dir) {
            glm::vec3 p; glm::vec2 d;
            if (highway::point_on(li, s, p, d)) route.push_back(glm::vec4(p, v));
        }
        if (slash == std::string::npos) break;
        at = slash + 1;
    }
    return route.size() >= 4;
}
// [marks 2026-12-05] A dirt road by its name as a test drive's route (VIBE_TEST_DRIVE=track[:<laps>[:<m/s>]] - the race
// track's loop, laps after one another; access[:<m/s>] - its access road; quarry[:<m/s>] - the quarry's haul road), at
// a driver's speed (default 12 m/s): the tyre tracks in the soil are looked at from the driving view on the next lap.
inline bool dirt_route(const std::string& spec, std::vector<glm::vec4>& route) {
    char name[16] = {}; float a = 0.0f, b = 0.0f;
    const int n = std::sscanf(spec.c_str(), "%15[a-z]:%f:%f", name, &a, &b);
    if (n < 1) return false;
    int loop = -1, access = -1;
    highway::track_lines(loop, access);
    const std::string nm(name);
    const int li = nm == "track" ? loop : nm == "access" ? access : nm == "quarry" ? highway::quarry_road_line() : -1;
    if (li < 0 || (nm != "track" && nm != "access" && nm != "quarry")) return false;
    const int laps = nm == "track" && n >= 2 ? std::clamp(int(a), 1, 5) : 1;
    const float v = nm == "track" ? (n >= 3 ? b : 12.0f) : (n >= 2 ? a : 12.0f);
    const std::vector<glm::vec3>& P = highway::line_points(li);
    route.clear();
    for (int l = 0; l < laps; ++l)
        for (size_t i = (l > 0 ? 1 : 0); i < P.size(); ++i) route.push_back(glm::vec4(P[i], v));
    return route.size() >= 4;
}

// Seat IK and camera effects consume the drawn pose. In Road movie it
// comes from the road path, without starting a second physics simulation.
template<class Car> inline bool has_driven_pose(const Car* car) {
    return car && car->driving && (car->spawned || (showcase::active == showcase::Drive && car->posed));
}

inline void prefetch_vehicle_body(const std::string& base) {
    const auto path = base+"/body.mesh";
    g_car_reads[path] = startup::preparation->submit(0,32,[path] {
        return game::load_mesh_groups(path.c_str());
    });
}
}  // namespace jeep_shared

// THE CAR KINDS' GEOMETRY STREAMS (2026-12-25; before, the traffic-only kinds waited for their first car and then all
// 36 kinds stayed on the card). Every shared part - a kind's body, doors, wheel, the metal behind its pieces - has a slot:
//  - in RAM it waits packed (`kept`, the same copy the damage model bends from: state/car_damage.h);
//  - (the distances and times: engine/vehicle_stream_rule.h)
//  - it goes to the card when a car of the kind comes near the eye (unpacked on a worker, uploaded
//    within the frame's budget), or at once when a car that needs it is suddenly there (a travel, a taken car, a blow);
//  - in its FAR VERSION while every car of the kind is far off (mesh_lod.h far_version: a tenth of the memory); the whole
//    one is made beside it as one comes nearer and takes over when the card has it - no frame without the car;
//  - it is given back when no car showed it for a while and none of the kind is near.
// Every record that draws it (jeep_draw_, a damaged car's `orig`) names the slot and the loading it took its buffers
// from (`vehicle_gen`): a record of an earlier loading is brought up to date by resolve_vehicle_part before it is drawn.
// Transforms, collision shapes, materials and network slots do not depend on any of this. Only jeep_owned_ owns the buffers.
struct VulkanEngine::VehicleUpload {
    game::LevelMesh look;                        // material and flags: no vertices, no indices
    std::vector<game::LevelVertex> verts;        // as read, until `kept` is written and the card has it
    std::vector<uint32_t> idx;
    std::shared_ptr<PackedMesh> kept = std::make_shared<PackedMesh>();
    std::shared_future<void> packing;            // `kept` is written, `verts` read, until this is done
    std::shared_future<MeshLods> lods;           // (start-up: made beforehand)
    struct Ready {                               // what an upload takes
        std::vector<game::LevelVertex> verts; std::vector<uint32_t> idx; MeshLods lods;
        uint32_t whole_idx = 0;                  // (a far version: the whole mesh's index count)
        bool there = false, whole = true;
    } ready;
    CastleMeshGpu next;                          // the other version, on its way to the card
    bool     coming = false, coming_whole = false;
    size_t   owner = 0;
    int      kind = -1;                          // -1: the metal behind a piece, asked for only when it shows
    uint32_t gen = 0;                            // the loading now on the card, 0: none
    bool     whole = false;                      // ... and which version it is
    std::atomic<bool> no_far{false};             // (it has no far version worth having)
    double   used = 0.0;                         // when a car last showed it (s)
    bool packed() const { return packing.valid() && packing.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
    bool raw() const { return !idx.empty(); }
    void drop_raw() { std::vector<game::LevelVertex>().swap(verts); std::vector<uint32_t>().swap(idx); lods = {}; }
    bool has_lods() const {                      // (make_mesh_part's own rule)
        static const bool off = std::getenv("VIBE_NO_MESH_LOD") != nullptr;
        return !off && !look.sway && look.tex_albedo != -3 && look.tex_albedo != -7 && !look.full_emissive;
    }
    // The vertices, indices and levels of one version. Any thread, while nobody drops the raw ones.
    Ready make(bool want_whole) {
        Ready r;
        if (raw()) { r.verts = verts; r.idx = idx; } else kept->unpack(r.verts, r.idx);
        r.there = true;
        if (!has_lods()) { no_far = true; return r; }
        r.lods = lods.valid() ? lods.get() : MeshLods{};
        if (!r.lods.levels) r.lods = build_mesh_lods_cached(reinterpret_cast<const Vertex*>(r.verts.data()), r.verts.size(), r.idx.data(), r.idx.size());
        if (want_whole || no_far) return r;
        static_assert(sizeof(Vertex) == sizeof(game::LevelVertex));
        std::vector<Vertex> fv; std::vector<uint32_t> fi; MeshLods fl;
        if (!far_version(reinterpret_cast<const Vertex*>(r.verts.data()), r.verts.size(), r.idx.size(), r.lods, vehicle_stream::kFarErr, fv, fi, fl)) { no_far = true; return r; }
        r.whole_idx = uint32_t(r.idx.size());
        r.verts.resize(fv.size()); std::memcpy(r.verts.data(), fv.data(), fv.size() * sizeof(Vertex));
        r.verts.shrink_to_fit(); r.idx = std::move(fi); r.lods = std::move(fl);
        r.whole = false;
        return r;
    }
};
struct VulkanEngine::VehicleStream {
    struct Unpacked { std::shared_ptr<VehicleUpload> task; VehicleUpload::Ready made; };
    std::future<std::vector<Unpacked>> unpacking;      // one worker, the nearest kind first
    std::vector<std::future<void>> packers;
    VehicleStream() { nearest.fill(1e30f); shown.fill(1e30f); }
    std::array<float, 256> nearest{};                  // per kind: the nearest car of it, squared
    std::array<float, 256> shown{};                    // per kind: the nearest one drawn in the last picture, squared
    std::array<bool, 256> whole{};                     // per kind: the version wanted
    std::vector<uint32_t> coming;                      // slots whose other version is on its way
    uint32_t gen = 0;
    size_t loads = 0, frees = 0;
    // THE MINIATURES (vehicle_stream_rule.h kMini): per kind the painted skin and the rest, made on one worker, never given back.
    struct Mini { bool asked = false, there = false; CastleMeshGpu part[2]; bool has[2] = {}; glm::vec3 lo[2], hi[2]; };
    std::array<Mini, 256> mini;
    struct MiniMade { int kind = -1; game::LevelMesh mesh[2]; MeshLods lods[2]; };
    std::vector<std::pair<int, std::future<MiniMade>>> mini_making;
    // what is drawn of them: two records a car, in a place that stays the car's while it is far (the passes keep a record's
    // address and its level); a car: its JeepState, or 1 + its number among the views
    struct Far { uint32_t rec = 0; uint64_t seen = 0; glm::mat4 xf{1.0f}; };
    static constexpr uint32_t kFarCars = 512;
    std::unordered_map<uintptr_t, Far> far_cars;
    std::vector<uint32_t> far_free;
    std::vector<CastleMeshGpu> far_recs;               // (2 * kFarCars, never resized)
    std::vector<const CastleMeshGpu*> far_out;
    std::vector<uint8_t> instead;                      // per jeep_draw_: 1, its car is drawn as its miniature
    size_t dropping = 0;                               // the raw start-up copies are let go a few a frame
};
namespace jeep_shared {
inline glm::vec3 npc_paint_of(uint8_t look, bool police, bool ambulance, int& tex);      // (below, with the NPC cars)
// A model folder's number in the stream's tables: its traffic kind, else one of its own (the race cars, the airfield's
// vehicles, the vans: no kind of the traffic). -1: the tables are full, it loads when it shows.
inline int vehicle_own_kind(const std::string& dir) {
    static std::unordered_map<std::string, int> own;
    if (const auto it = own.find(dir); it != own.end()) return it->second;
    if (own.size() >= 128) return -1;
    const int k = 128 + int(own.size());
    own.emplace(dir, k);
    return k;
}
inline int vehicle_stream_kind(const std::string& dir) {
    const int k = dir_kind(dir);
    return k >= 0 && k < 128 ? k : vehicle_own_kind(dir);
}

// Grip, skid marks and tyre spray must agree on ground-level asphalt.
// Bruna's road and parking apron are baked into the natural height.
inline bool paved_contact(glm::vec3 g, float ground) {
    // (a bridge's deck, also where it runs out onto the land and the ground is right under it)
    if (float dh = 0.0f; highway::deck(g.x,g.z,dh) && g.y > dh-.6f) return true;
    return northbank::on_pavement(g.x,g.z) || g.y>ground+.15f ||
           (globe::current().home && volcano::sample(g.x,g.z).road<volcano::half_width);
}

// SNOW ON THE CARS (2026-11-27). Winter lays snow on what faces up (scene_ubo.glsl snow_cover),
// cars included; a car that drives loses it: the share it still carries goes down by speed x
// time - 60 s at 72 km/h, never faster than 15 s - and comes back on one that stands in falling
// snow over about three minutes (by how hard it snows). The NPC cars' in npc_cars_place.
// (2026-12-01: and its own wetness - the weather each car carries, engine/weather_surface.h
//  car_weather_step: a roof over it - a ray straight up through what does not move, every half
//  second - keeps rain and snow off; it dries there, and wets when it is driven out into the rain.
//  `snow` is now absolute; jeep_snow_fill hands the shader its share of the ground's.)
template <class Car> inline void car_weather_tick(Car& c, float speed, float dt, const PhysicsWorld* phys, CarWeatherIn in, float game_rate) {
    c.roof_check -= dt;
    if (c.roof_check <= 0.0f && phys) {
        c.roof_check = 0.5f;
        const glm::vec3 top = glm::vec3(c.st.body[3]) + glm::vec3(0.0f, 1.6f, 0.0f);
        c.roofed = phys->raycast_static(top, glm::vec3(0.0f, 1.0f, 0.0f), 40.0f).hit;
    }
    in.roofed = c.roofed; in.speed = speed;
    car_weather_step(c.wet, c.snow, in, dt * game_rate, dt);
}

// The cars as obstacles for a player on foot (props.cpp, the per-tick collision list). The
// player collides with axis-aligned boxes only and a car stands at any angle, so each of a
// car's collision boxes is cut along its length into pieces about as long as it is wide, and
// each piece's own axis-aligned bound goes in: a stair-stepped outline no more than a hand
// wider than the car, instead of one bound of the whole car (which at 45 degrees is a square
// of its length). Not the car this player sits in. Until 2026-11-24 a car was nothing to a
// walker: one walked through it.
// AN AIRCRAFT ON THE GROUND IS SOLID (2026-12-03): the aircraft that taxi (taxi_world.cpp: the flights with
// `taxi >= 0`, also while they stand at their stand or hold short) as bodies - a fuselage and a wing, two boxes in
// the aircraft's own frame (z along its nose), 9.6 m long and wide as npc::TaxiParams says. For the driven car
// they go in with the other cars' bodies (cars_collide -> PhysicsWorld::vehicle_set_cars, keys 5000+), for a
// player on foot as cut-up axis-aligned boxes like a car's (jeep_player_colliders). Until now one drove and
// walked straight through them.
inline const std::vector<PhysicsWorld::StaticBox>& aircraft_boxes() {
    static const std::vector<PhysicsWorld::StaticBox> B = [] {
        std::vector<PhysicsWorld::StaticBox> b(2);
        b[0].center = glm::vec3(0.0f, 0.1f, 0.0f);   b[0].half_extents = glm::vec3(0.85f, 1.0f, 4.7f);     // the fuselage
        b[1].center = glm::vec3(0.0f, -0.1f, -0.6f); b[1].half_extents = glm::vec3(4.7f, 0.35f, 1.3f);     // the wing
        return b;
    }();
    return B;
}
inline glm::mat4 aircraft_body(glm::vec3 pos, glm::vec3 fwd) {
    glm::vec3 f(fwd.x, 0.0f, fwd.z);
    f = glm::dot(f, f) > 1e-6f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, -1.0f);
    glm::mat4 M(1.0f);
    M[0] = glm::vec4(f.z, 0.0f, -f.x, 0.0f); M[2] = glm::vec4(f, 0.0f); M[3] = glm::vec4(pos, 1.0f);
    return M;
}

// ---------------------------------------------------------------------------------------
// The cars of the NPC engine (src/npc; npc_world.cpp steps it). They have no physics: a body
// matrix on the road and wheels that roll, as another machine's car is shown. There can be
// thirty of them round the course, so a few cars are made once (copies of the loaded kinds:
// the same meshes, their own places) and lent each frame to the NPC cars nearest the eye.
// One that is lent to nobody stands far under the ground.
// Taking an accessible car from the NPC world. A car that stands or barely
// rolls (npc::kTakeSpeed) - parked in a bay, at a pump, or stopped on the road because a player
// stands in its way (the cars do not drive into players on foot: npc::World::set_walkers) - is
// taken by walking up to it and getting in. Whoever sits in it is put out beside it
// (npc::World::take_car). A model taken out of the pool of lent cars is replaced by a new one
// (npc_car_add), so the traffic keeps its looks however many are taken; the only limit is the
// number of players' cars the network can name (net::kMaxCars).
// Three steps, the same alone and on a network:
//   1. whoever wants it asks (npc_request_car): the host and a machine that plays alone ask
//      themselves; a client sends Event::NpcCarTake and waits;
//   2. the authority decides (npc_host_take): npc::World::take_car lets the car go (its people
//      stay behind on foot, and later another car joins the traffic), the car gets the next
//      number in the list of players' cars, and everybody is told (Event::NpcCarTaken: which
//      agent, which number, kind, paint, where it stands, who gets in);
//   3. every machine makes it (npc_car_make): a model of that kind leaves the pool of lent
//      cars and joins jeep_all_ under that number - from then on it is a car like the others
//      (jeep_net_send / jeep_net_receive carry it). The one who asked gets in.
// Somebody who joins later is told of all of them again (npc_taken_tick).
inline const glm::vec3 kPolicePaint(0.86f, 0.86f, 0.84f);       // the police's white (2026-12-10: olive drab before - the livery is the model's: assets/police)
// THE PAINT'S FINISH (npc/car_kinds.h car_finish): the material a painted part is drawn with - cube.frag /
// deferred_lighting.frag "CAR PAINT": -6 a clear coat over solid paint, -13 over metallic flakes, -14 matte
// (satin, no coat), -15 a work vehicle's coat dulled by dust.
inline int finish_tex(npc::PaintFinish f) { return f == npc::kFinishMetallic ? -13 : f == npc::kFinishMatte ? -14 : f == npc::kFinishWork ? -15 : -6; }
// A car's paint and finish on every drawn part that carries the body's paint.
template <class Draws, class Car>
void paint_car(Draws& draws, const Car& J, const glm::vec3& paint, int tex) {
    for (size_t i = 0; i < J.painted.size(); ++i)
        if (J.painted[i]) { auto& g = draws[J.draw_first + i]; g.tint = paint; g.fallback = paint; g.tex_albedo = g.tex_normal = tex; }
}
// Apply service liveries before selecting a civilian paint.
inline glm::vec3 npc_paint_of(uint8_t look, bool police, bool ambulance, int& tex) {
    const int kind = npc::car_kind(look);
    if (police && look==npc::kMilitaryLook) { tex=-14; return {.105f,.138f,.105f}; }
    if (police && look==npc::kArmourLook) { tex=-14; return {.145f,.165f,.103f}; }
    if (police)                   { tex = -6; return kPolicePaint; }
    if (ambulance || kind == npc::kAmbulance) { tex = -6; return glm::vec3(0.86f, 0.86f, 0.84f); }
    if (kind == npc::kTipper)     { tex = -15; return glm::vec3(0.85f, 0.40f, 0.05f); }
    if (npc::car_show_kind(look) == npc::kTow) { tex = -6; return glm::vec3(0.86f, 0.62f, 0.05f); }      // (the recovery trucks' livery: signal yellow, gloss)
    const npc::PaintFinish f = npc::car_finish(look);
    tex = finish_tex(f);
    if (std::getenv("VIBE_TEST_PAINT_MATTE")) tex = car_paint::satin;
    else if (std::getenv("VIBE_TEST_PAINT_GLOSS") && f==npc::kFinishMatte) tex = car_paint::solid;
    return car_colour::road(look);
}

inline glm::mat4 crash_tilt_m(const std::unordered_map<const void*, CarTilt>& m, const void* car) {
    const auto it = m.find(car);
    if (it == m.end()) return glm::mat4(1.0f);
    const car_tilt::State& s = it->second.s; const car_tilt::Car& c = it->second.c;
    const glm::vec3 pivot(s.roll > 0.0f ? -c.half_track : c.half_track, 0.0f, it->second.zmid + (s.pitch > 0.0f ? c.half_wb : -c.half_wb));
    const auto tilt=glm::translate(glm::mat4(1.0f), pivot) * glm::rotate(glm::mat4(1.0f), s.pitch, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), s.roll, glm::vec3(0.0f, 0.0f, 1.0f)) * glm::translate(glm::mat4(1.0f), -pivot);
    return it->second.handoff.draw(tilt);
}
}  // namespace jeep_shared
#define VIBE_CAR_WEATHER_IN(in) CarWeatherIn in; \
    in.rain = eng.env_->rain; in.snowfall = eng.env_->snowfall; in.sun = eng.env_->ws_sun; in.wind = eng.wx_cur_.wind; \
    in.humidity = std::max(eng.wx_cur_.fog, 0.6f * eng.wx_cur_.overcast); in.temp_c = eng.env_->temp_c; in.melt_per_h = eng.env_->ws.melt;
using namespace jeep_shared;
}  // namespace vibe
