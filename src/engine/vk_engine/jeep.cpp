// The jeep: a vehicle to get in and drive.
//
//   model      assets/jeep/{body,wheel,steering}.mesh + jeep.json (tools/jeep/make_jeep.py,
//              Blender): one mesh group per material, the wheel once (drawn four times).
//   physics    Jolt's wheeled vehicle (PhysicsWorld::vehicle_*): a 1.25 t body on four sprung
//              wheels, an engine with a torque curve, clutch, four gears and reverse, a
//              differential on each axle, tyres whose grip falls off with slip, anti-roll bars.
//              It is an ordinary rigid body: it rolls over, bounces off trees and rails, and
//              lands as hard as it fell.
//   the world  The home tile has a heightfield in Jolt; the rest of the planet does not. So the
//              ground round the jeep is given to Jolt as a patch (254 m square at 2 m, made on
//              a worker thread from the same formula everything else stands on - the road's
//              shelf, crown and undulation included) that follows the jeep, and what stands
//              near it as boxes: tree trunks, the road's guard rail, buildings.
//   driving    Use (E) at the door gets in and out. Forward / back: accelerate, brake, and -
//              once stopped - reverse. Left / right or the stick: steering, lighter at speed.
//              Jump (space): handbrake - with the throttle from a standstill a burnout. The
//              camera follows behind and a little above (the middle mouse button: nearer,
//              farther, from the driver's seat); the right mouse button looks round, and it
//              swings back when let go.
//
// Drawn through the static-mesh path (CastleMeshGpu with a transform), so it is lit, shadowed
// and ray traced like everything else. Home's chart only (the course lies within it).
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
static glm::mat4 crash_tilt_m(const std::unordered_map<const void*, CarTilt>& m, const void* car);      // (crashes round 5; below cars_collide)

npc::VehicleSpace* vspace_ptr();       // (vehicle_space_world.cpp)
void hud_notice(const char* text, float seconds);      // (ui/ui_gamehud.cpp: a short line under the crosshair)


namespace {
// The tyres of the cars that are heard (car_audio_tick): each one's source, by the car; the clip (0 not asked for, 1 there, -1 none).
std::unordered_map<const void*, uint32_t> g_roll;
bool g_test_left = false;       // ([carsnd] VIBE_TEST_KEYS X got the driver out: VIBE_TEST_JEEP does not put him back)
// HOW A PLACED CAR RIDES (npc/car_ride.h): each lent NPC car's two axles as masses on springs over the ground
// (the same index as npc_cars_), and whose they are - another agent's car starts at rest.
struct NpcRide { npc::RoadSamples road; npc::AxleRide f, r; uint64_t frame = 0; int agent = -1; float cool = 0.0f; };
std::vector<NpcRide> g_npc_ride;
int g_roll_clip = 0;
// (the cars' mesh files parsed once while the car list is made - init_jeep: several cars share a
//  model in other paint; each still gets meshes of its own, its damage dents them - then dropped)
std::map<std::string, std::vector<game::MeshGroup>> g_mesh_file_cache;
bool g_mesh_file_cache_on = false;
using CarGroups = std::vector<game::MeshGroup>;
std::map<std::string,std::future<CarGroups>> g_car_reads;
double g_car_read_wait = 0;
// (... and a kind's body AFTER it is cut for its pieces: the same cut for every colour of the kind - 15 to 65 ms each,
//  five of the seventeen cars at start-up are a kind seen before. 2026-12-04)
std::map<std::string, std::vector<game::MeshGroup>> g_body_cut_cache;
// (... and after its doors were taken out and closed: car_door.h. 2026-12-22)
struct DoorCut { car_door::Report report; std::vector<game::MeshGroup> body; std::array<std::vector<game::MeshGroup>, 2> door; };
std::map<std::string, DoorCut> g_door_cache;
// (... and THE PARTS MADE FROM THEM, 2026-12-07, the engine round: a second car of a model shares the first one's vertex and
//  index buffers, levels of detail and ray-tracing structure - as the NPC pool's copies always did (npc_car_add). Paint,
//  finish and race number are the part's own fields, not its vertices; a car that is dented gets buffers of its own
//  then (car_damage.cpp: made on the first dent, its kind's kept to restore). 36 standing cars held 169 MB of
//  geometry, 16 of them a model already there. Key: the model's folder, the piece, the group and its arrays' sizes and
//  a sample of its corners. Freed with the cars (destroy_jeep: the buffers are jeep_owned_'s). VIBE_CARS_UNSHARED=1:
//  every car its own, as before.)
uint64_t g_car_part_gen = 0;      // (the cache itself is jeep_load's - the part type is the engine's own; destroy_jeep moves this on to empty it)
std::string car_part_key(const std::string& dir, int part, const game::MeshGroup& g) {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&](const void* p, size_t n) { const unsigned char* b = static_cast<const unsigned char*>(p); for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; } };
    const size_t nv = g.mesh.verts.size(), step = std::max<size_t>(1, nv / 97);
    for (size_t i = 0; i < nv; i += step) mix(&g.mesh.verts[i], sizeof(game::LevelVertex));
    const size_t ni = g.mesh.idx.size(), istep = std::max<size_t>(1, ni / 97);
    for (size_t i = 0; i < ni; i += istep) mix(&g.mesh.idx[i], sizeof(uint32_t));
    char t[96];
    std::snprintf(t, sizeof(t), "|%d|%zu|%zu|%016llx", part, nv, ni, static_cast<unsigned long long>(h));
    return dir + "|" + g.name + t;
}
std::vector<game::MeshGroup> car_mesh_groups(const std::string& path) {
    if (!g_mesh_file_cache_on) return game::load_mesh_groups(path.c_str());
    auto it = g_mesh_file_cache.find(path);
    if (it == g_mesh_file_cache.end()) {
        auto pending = g_car_reads.find(path);
        if (pending == g_car_reads.end())
            it = g_mesh_file_cache.emplace(path, game::load_mesh_groups(path.c_str())).first;
        else {
            const auto t = std::chrono::steady_clock::now();
            it = g_mesh_file_cache.emplace(path, pending->second.get()).first;
            g_car_read_wait += std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count();
        }
    }
    return it->second;
}

constexpr int   kPatchN = vehicle_ground::samples;
constexpr float kPatchCell = vehicle_ground::spacing;
bool g_car_tune_old = false;            // VIBE_CAR_TUNE=old: the handling before 2026-11-27 (init_jeep)

// How much light falls on the ground from the sky by day, in lux, for the sun's height (degrees)
// and the cloud's share of the direct light (1 clear): a clear noon ~100,000, sunset ~400, the end
// of civil twilight (-6) ~3, night under 0.3. What a car's head light is measured against.
float daylight_lux(float sun_deg, float direct) {
    if (sun_deg > 0.0f) {
        const float s = std::sin(glm::radians(sun_deg));
        return 400.0f + (100000.0f * s * (0.25f + 0.75f * direct) + 18000.0f * std::sqrt(s));
    }
    if (sun_deg > -6.0f) return 3.0f * std::pow(400.0f / 3.0f, (sun_deg + 6.0f) / 6.0f);
    return std::max(0.25f, 3.0f * std::pow(0.1f, (-6.0f - sun_deg) / 6.0f));
}

struct JMat { const char* name; int tex; glm::vec3 tint; float tile; glm::vec3 emissive; bool full; };
// (-1 painted, -2 bare metal, -3 glass; 29 = the pavilion's woven fabric)
const JMat kJMats[] = {
    { "j_paint",       34, { 0.80f, 0.84f, 0.74f }, 0.9f, {}, false },
    { "j_paint_dark",  34, { 0.40f, 0.42f, 0.38f }, 0.9f, {}, false },
    { "j_steel",       -1, { 0.030f, 0.032f, 0.036f }, 1.0f, {}, false },
    { "j_metal",       -2, { 0.52f, 0.53f, 0.55f }, 1.0f, {}, false },
    { "j_rim",         34, { 0.70f, 0.74f, 0.66f }, 0.5f, {}, false },
    { "j_tyre",        -1, { 0.016f, 0.016f, 0.017f }, 1.0f, {}, false },
    { "j_seat",        35, { 0.95f, 0.92f, 0.86f }, 0.45f, {}, false },
    { "j_rubber",      -1, { 0.014f, 0.014f, 0.015f }, 1.0f, {}, false },
    { "j_glass",       -3, { 0.045f, 0.075f, 0.080f }, 1.0f, {}, false },
    { "j_light",       -1, { 0.90f, 0.89f, 0.82f }, 1.0f, { 0.9f, 0.86f, 0.70f }, true },
    { "j_light_red",   -1, { 0.55f, 0.03f, 0.02f }, 1.0f, { 0.8f, 0.04f, 0.03f }, true },
    { "j_light_amber", -1, { 0.80f, 0.38f, 0.03f }, 1.0f, {}, false },
    // (2026-12-03, the lamps as sections - engine/car_lamps.h: running lights, the lit lens round a beam, brake, reverse)
    { "j_light_drl",   -1, { 0.90f, 0.91f, 0.93f }, 1.0f, {}, false },
    { "j_light_lens",  -1, { 0.80f, 0.80f, 0.77f }, 1.0f, {}, false },
    { "j_light_brake", -1, { 0.40f, 0.02f, 0.02f }, 1.0f, {}, false },
    { "j_light_rev",   -1, { 0.86f, 0.86f, 0.84f }, 1.0f, {}, false },
    { "j_dash",        -1, { 0.022f, 0.024f, 0.022f }, 1.0f, {}, false },
    { "j_gauge",       -1, { 0.78f, 0.77f, 0.70f }, 1.0f, {}, false },
};
// The sports car's (assets/sportscar).
const JMat kSMats[] = {
    { car_underbody::frame, -1, { .049f,.052f,.055f }, 1.f, {}, false },
    { car_underbody::steel, -2, { .28f,.255f,.211f }, 1.f, {}, false },
    { "s_ivory",      -6, { .86f,.77f,.60f }, 1.f, {}, false },
    { "s_fjord",     -13, { .008f,.060f,.061f }, 1.f, {}, false },
    { "s_saffron",    -6, { 1.f,.50f,.044f }, 1.f, {}, false },
    { "s_vermilion",  -6, { .69f,.04f,.012f }, 1.f, {}, false },
    { "s_bronze",     -2, { .48f,.23f,.088f }, 1.f, {}, false },
    { "s_canyon",    -13, { .42f,.058f,.01f }, 1.f, {}, false },
    { "s_umber",      -6, { .19f,.032f,.012f }, 1.f, {}, false },
    { "s_ice",         -6, { .91f,.95f,1.f }, 1.f, {}, false },
    { "s_ember",       -6, { 1.f,.115f,.008f }, 1.f, {}, false },
    { "s_lime",        -6, { .71f,.98f,.012f }, 1.f, {}, false },
    { "s_ink",        -13, { .009f,.019f,.048f }, 1.f, {}, false },
    { "s_titanium",    -2, { .18f,.19f,.22f }, 1.f, {}, false },
    { "s_paint",       -6, { 0.62f, 0.022f, 0.018f }, 1.0f, {}, false },
    { "s_paint_dark",  -1, { 0.020f, 0.020f, 0.022f }, 1.0f, {}, false },
    { "s_carbon",      -1, { 0.030f, 0.031f, 0.034f }, 1.0f, {}, false },
    { "s_glass",       -3, { 0.045f, 0.075f, 0.080f }, 1.0f, {}, false },
    { "s_rim",         -2, { 0.60f, 0.61f, 0.63f }, 1.0f, {}, false },
    { "s_tyre",        -1, { 0.016f, 0.016f, 0.017f }, 1.0f, {}, false },
    { "s_brake",       -2, { 0.42f, 0.42f, 0.44f }, 1.0f, {}, false },
    { "s_caliper",     -1, { 0.85f, 0.62f, 0.03f }, 1.0f, {}, false },
    { "s_seat",        35, { 0.78f, 0.52f, 0.30f }, 0.5f, {}, false },
    { "s_dash",        -1, { 0.022f, 0.022f, 0.024f }, 1.0f, {}, false },
    { "s_metal",       -4, { 0.70f, 0.71f, 0.73f }, 1.0f, {}, false },
    { "s_rubber",      -1, { 0.014f, 0.014f, 0.015f }, 1.0f, {}, false },
    { "s_light",       -1, { 0.92f, 0.92f, 0.88f }, 1.0f, { 0.9f, 0.88f, 0.76f }, true },
    { "s_light_red",   -1, { 0.60f, 0.02f, 0.02f }, 1.0f, { 0.9f, 0.03f, 0.02f }, true },
    { "s_light_amber", -1, { 0.80f, 0.38f, 0.03f }, 1.0f, {}, false },
    { "s_light_drl",   -1, { 0.90f, 0.91f, 0.93f }, 1.0f, {}, false },
    { "s_light_lens",  -1, { 0.80f, 0.80f, 0.77f }, 1.0f, {}, false },
    { "s_light_brake", -1, { 0.40f, 0.02f, 0.02f }, 1.0f, {}, false },
    { "s_light_rev",   -1, { 0.86f, 0.86f, 0.84f }, 1.0f, {}, false },
    { "s_gauge",       -1, { 0.80f, 0.79f, 0.74f }, 1.0f, {}, false },
    // the ambulance's livery (tools/ambulance/make_ambulance.py): red and yellow blocks, the lenses of its beacons
    { "s_red",         -1, { 0.62f, 0.035f, 0.030f }, 1.0f, {}, false },
    { "s_yellow",      -1, { 0.86f, 0.66f, 0.04f }, 1.0f, { 0.02f, 0.015f, 0.0f }, false },
    { "s_blue",        -1, { 0.05f, 0.14f, 0.70f }, 1.0f, { 0.0f, 0.01f, 0.05f }, false },
    // the police car's livery (tools/police/make_police.py; s_yellow above): the uniform's navy - the check band, POLICE
    { "s_navy",        -1, { 0.012f, 0.022f, 0.075f }, 1.0f, {}, false },
    // the banger's wear (tools/banger/make_banger.py): a replaced panel in grey primer, rust, silver tape
    { "s_primer",      -1, { 0.30f, 0.31f, 0.30f }, 1.0f, {}, false },
    { "s_rust",        -1, { 0.20f, 0.075f, 0.025f }, 1.0f, {}, false },
    { "s_tape",        -2, { 0.55f, 0.55f, 0.53f }, 1.0f, {}, false },
};
const JMat* jmat(const std::string& n0) {
    const std::string n = n0.substr(0, n0.find('@'));      // ("@r": the right-hand half of a group split by side - car_lamps_scan)
    for (const JMat& m : kSMats) if (n == m.name) return &m;

    for (const JMat& m : kJMats) if (n == m.name) return &m;
    return &kJMats[2];
}

// The numbers after "key" in the JSON text (as many as there are before the next letter).
std::vector<float> json_nums(const std::string& t, const std::string& key, size_t from = 0, size_t* end = nullptr) {
    std::vector<float> out;
    size_t i = t.find("\"" + key + "\"", from);
    if (i == std::string::npos) return out;
    i = t.find(':', i);
    if (i == std::string::npos) return out;
    ++i;
    while (i < t.size()) {
        const char c = t[i];
        if (c == '-' || c == '.' || (c >= '0' && c <= '9')) {
            char* e = nullptr;
            out.push_back(std::strtof(t.c_str() + i, &e));
            i = size_t(e - t.c_str());
        } else if (c == '"' || c == '}' ) break;
        else ++i;
    }
    if (end) *end = i;
    return out;
}
glm::vec3 v3(const std::vector<float>& v, size_t at, glm::vec3 def) { return v.size() >= at + 3 ? glm::vec3(v[at], v[at + 1], v[at + 2]) : def; }


// THE KINDS OF CAR (npc/car_kinds.h): the kind a model folder is (-1: none of them - the jeep),
// and the first loaded car of a kind (the model the NPC pool and taken cars copy).
int dir_kind(const std::string& dir) {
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

float hash_f(float v) { return std::floor(v * 4.0f); }
float rnd01() { static uint32_t s = 0x9E3779B9u; s = s * 1664525u + 1013904223u; return float(s >> 8) / 16777216.0f; }

}  // namespace

// (the players' cars that stand in the hill track's pull-out: init_jeep, jeep_tick "THE HILL TRACK'S CARS")
static std::vector<const void*> g_hill_cars;
static void* g_tow_model = nullptr;      // (2026-12-05: the recovery truck's model, a JeepState - not a players' car; init_jeep)
#define TOW_MODEL (static_cast<JeepState*>(g_tow_model))
// (2026-12-05, "drive all cars": the road works' roller's model - not a players' car, as the recovery truck; and where the
//  airfield's vehicles stand - assets/airfield/vehicles.spots, x z yaw by the airfield's origin: init_jeep, jeep_tick)
static void* g_roller_model = nullptr;
#define ROLLER_MODEL (static_cast<JeepState*>(g_roller_model))
// (2026-12-10: the police car's model - assets/police, tools/police/make_police.py: not a players' car; only the NPC pool's copies are drawn)
static void* g_police_model = nullptr;
static void* g_reserve[2]{};
static int police_model_kind(uint8_t look) {
    const int k=npc::response_model(look);
    return k!=npc::kPoliceCar && g_reserve[k-npc::kMilitaryModel] ? k : npc::kPoliceCar;
}
#define POLICE_MODEL (static_cast<JeepState*>(g_police_model))
static std::vector<std::pair<const void*, glm::vec3>> g_spot_cars;
// (2026-12-10: the tow yard's own recovery truck - a players' car; works_world.cpp draws its deck on it)
static const void* g_yard_truck = nullptr;
const void* tow_yard_truck() { return g_yard_truck; }
bool tow_yard_truck_spot(glm::vec3& pos, float& yaw);      // (places/tow_yard.cpp: where it is parked)
// The hill track as a test drive's route (VIBE_TEST_DRIVE=hill): its points, w = the speed to hold there (8 m/s, 5 in its tight bends).
static bool hill_route(std::vector<glm::vec4>& route) {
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
static bool line_route(const std::string& spec, std::vector<glm::vec4>& route) {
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
// [jx 2026-12-11] A road by its NAME as a test drive's route (VIBE_TEST_DRIVE=road:<id>[:<m/s>[:<metres>]] - highway::road_ids:
// tower, hospital, shoreside/access, power_station/access, track/access ...): its centre line from its first point, the
// whole of it or its first <metres>, at <m/s> (default 10). Needs no line number or chainage: it follows a rebake.
static bool road_route(const std::string& spec, std::vector<glm::vec4>& route) {
    // VIBE_TEST_DRIVE=road:bruna:<m/s>:<start station>:<end station>
    if (spec.rfind("road:bruna",0)==0) {
        const auto& road=volcano::route();
        int first=4, last=int(road.size());
        float speed=10;
        std::sscanf(spec.c_str(),"road:bruna:%f:%d:%d",&speed,&first,&last);
        route.clear();
        last=std::clamp(last,0,int(road.size()));
        if (first<0 || first>=int(road.size()) || first==last) return false;
        const int step=first<last ? 1 : -1; // descending stations drive down the pass
        // The driver measures braking and look-ahead in 3 m intervals.
        // Survey stations are about 8 m apart. Carry the remainder across bends.
        float next=0;
        for (int i=first;i+step!=last;i+=step) {
            const float length=glm::distance(road[i],road[i+step]);
            for (;next<length;next+=3.f)
                route.emplace_back(glm::mix(road[i],road[i+step],next/length),speed);
            next-=length;
        }
        return route.size()>=4;
    }
    if (spec.rfind("road:", 0) != 0) return false;
    const size_t c = spec.find(':', 5);
    const std::string id = spec.substr(5, c == std::string::npos ? std::string::npos : c - 5);
    float v = 10.0f, metres = 1e9f;
    if (c != std::string::npos) std::sscanf(spec.c_str() + c + 1, "%f:%f", &v, &metres);
    float s0 = 0.0f, s1 = 0.0f;
    if (!highway::road_range(id, s0, s1)) return false;
    route.clear();
    for (float s = s0; s <= std::min(s1, s0 + metres); s += 3.0f) {
        glm::vec3 p; glm::vec2 d;
        if (highway::road_point(id, s, p, d)) route.push_back(glm::vec4(p, v));
    }
    return route.size() >= 4;
}
// [marks 2026-12-05] A dirt road by its name as a test drive's route (VIBE_TEST_DRIVE=track[:<laps>[:<m/s>]] - the race
// track's loop, laps after one another; access[:<m/s>] - its access road; quarry[:<m/s>] - the quarry's haul road), at
// a driver's speed (default 12 m/s): the tyre tracks in the soil are looked at from the driving view on the next lap.
static bool dirt_route(const std::string& spec, std::vector<glm::vec4>& route) {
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

// Road movie owns a single car per shot. No contacts or velocity are carried
// over from the parked fleet or from the previous location.
template<class Car> static bool road_movie_pose(Car& J, float dt, int frame) {
    static showcase::RoadMovie movie;
    const int index = showcase::leg();
    const auto& leg = showcase::drives[index];
    const bool start = index != movie.legIndex;
    if (start) {
        std::vector<glm::vec4> route;
        const std::string spec(leg.route);
        if (!((spec == "hill" && hill_route(route)) || line_route(spec, route) || dirt_route(spec, route))
            || !movie.start(index, std::move(route), leg)) {
            log::warnf("[demo] cannot load route %s", leg.route);
            return false;
        }
        J.cam_init = false;
        J.door_hold = J.door[0] = J.door[1] = 0.f;
        J.st = {};
        log::infof("[demo] leg %d, %s, %s", index, J.dir.c_str(), leg.route);
    }
    const auto motion = movie.advance(dt);
    auto& pose = J.st;
    pose.active = true;
    pose.velocity = motion.velocity;
    pose.angular_velocity = {0, motion.yawRate, 0};
    const auto base = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.f), motion.position),
        motion.heading, glm::vec3(0,1,0)), motion.pitch, glm::vec3(1,0,0));
    // Lean the sprung body about its roll centre. Keep the wheels on the road.
    const glm::vec3 centre(0,J.tune.com_height,0);
    pose.body = glm::translate(glm::rotate(glm::translate(base, centre),
        movie.bank, glm::vec3(0,0,1)), -centre);
    pose.steer = std::clamp(-movie.steer*2.f, -1.f, 1.f);
    J.throttle_in = motion.throttle;
    pose.gear = std::clamp(1+int(movie.speed/8.f),1,6);
    pose.rpm = J.tune.engine_max_rpm * std::clamp(.22f+.78f*movie.speed/(8.f*pose.gear), .2f, .97f);
    const float radius = std::max(J.wheel_radius,.1f);
    for (int w=0; w<4; ++w) {
        const bool front = w<2;
        const auto hub = glm::rotate(glm::translate(base, J.wheel_pos[w]),
            front ? movie.steer : 0.f, glm::vec3(0,1,0));
        pose.wheel[w] = glm::rotate(hub,-(front ? movie.distance : movie.rearTravel)/radius,glm::vec3(1,0,0));
        pose.wheel_contact[w] = true;
        pose.wheel_slip[w] = front ? 0.f : std::abs(movie.slide);
        pose.wheel_spin[w] = movie.speed*(1.f+.68f*pose.wheel_slip[w])/radius;
    }
    if (frame%60==0)
        log::infof("[demo] drive %d: %.1f m, %.1f km/h, slide %.1f deg, height %.2f m",
            index, movie.distance, movie.speed*3.6f, glm::degrees(movie.slide), motion.position.y);
    return true;
}

bool VulkanEngine::jeep_driving() const { return jeep_ && jeep_->driving; }

// Seat IK and camera effects consume the drawn pose. In Road movie it
// comes from the road path, without starting a second physics simulation.
template<class Car> static bool has_driven_pose(const Car* car) {
    return car && car->driving && (car->spawned || (showcase::active == showcase::Drive && car->posed));
}

static void prefetch_vehicle_body(const std::string& base) {
    const auto path = base+"/body.mesh";
    g_car_reads[path] = startup::preparation->submit(0,32,[path] {
        return game::load_mesh_groups(path.c_str());
    });
}

// Decode the always-present fleet while Vulkan and terrain initialize.
// Optional vehicles remain demand-loaded. Only the main thread touches
// the vehicle registry, physics bodies, shared GPU parts and upload queue.
void VulkanEngine::prepare_vehicle_meshes() {
    if (std::getenv("VIBE_NO_BOOT_PREFETCH")) return;
    g_car_read_wait = 0;
    for (const char* dir : {"jeep","sportscar","saloon","pickup","hatchback","estate","suv","van",
                            "roadster","truck","ambulance","tipper","muscle","bus","towtruck","police","roller",
                            "strada","faro","quill","mesa","luma"}) {
        prefetch_vehicle_body(std::string("assets/")+dir);
    }
}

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
namespace {
glm::vec3 npc_paint_of(uint8_t look, bool police, bool ambulance, int& tex);      // (below, with the NPC cars)
// A model folder's number in the stream's tables: its traffic kind, else one of its own (the race cars, the airfield's
// vehicles, the vans: no kind of the traffic). -1: the tables are full, it loads when it shows.
int vehicle_own_kind(const std::string& dir) {
    static std::unordered_map<std::string, int> own;
    if (const auto it = own.find(dir); it != own.end()) return it->second;
    if (own.size() >= 128) return -1;
    const int k = 128 + int(own.size());
    own.emplace(dir, k);
    return k;
}
int vehicle_stream_kind(const std::string& dir) {
    const int k = dir_kind(dir);
    return k >= 0 && k < 128 ? k : vehicle_own_kind(dir);
}
// ... and in the miniatures' table: a fitted vehicle (assets/fleet: a camper on a pickup's chassis) is not its chassis.
int vehicle_mini_kind(const std::string& dir) {
    const int k = dir_kind(dir);
    const bool fitted = dir.rfind("assets/fleet/", 0) == 0 && k != npc::kMilitaryModel && k != npc::kArmourModel;
    return k >= 0 && k < 128 && !fitted ? k : vehicle_own_kind(dir);
}
// The kind whose shared parts it also uses (-1: none): the two response vehicles stand on the traffic's chassis.
int vehicle_base_kind(int k) { return k == npc::kMilitaryModel ? int(npc::kSuv) : k == npc::kArmourModel ? int(npc::kVan) : -1; }
double vehicle_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool vehicle_no_far() { static const bool v = std::getenv("VIBE_CAR_NO_FAR") != nullptr; return v; }      // VIBE_CAR_NO_FAR=1: a car kind's geometry always whole, however far its cars (to compare)
float vehicle_keep() { static const float s = std::getenv("VIBE_CAR_KEEP_S") ? float(std::atof(std::getenv("VIBE_CAR_KEEP_S"))) : vehicle_stream::kKeep; return s; }      // VIBE_CAR_KEEP_S=<s>: how long a car kind's geometry stays on the card unused (20)
}

VulkanEngine::CastleMeshGpu VulkanEngine::stage_vehicle_part(game::LevelMesh&& lm, int kind) {
    auto task=std::make_shared<VehicleUpload>();
    CastleMeshGpu g;
    g.bmin=g.bmax=glm::vec3(0.f,-20000.f,0.f); // hidden until jeep_place
    g.tex_albedo=lm.tex_albedo; g.tex_normal=lm.tex_normal;
    g.tint=lm.tint; g.fallback=lm.fallback;
    g.emissive=glm::vec4(lm.emissive,lm.full_emissive ? (lm.lit_by_day ? 2.f : 1.f) : 0.f);
    task->verts=std::move(lm.verts); task->idx=std::move(lm.idx);
    lm.verts.clear(); lm.idx.clear();
    task->look=std::move(lm);
    task->owner=jeep_owned_.size();
    vehicle_uploads_.push_back(task);
    g.vehicle_slot=uint32_t(vehicle_uploads_.size());
    jeep_owned_.emplace_back();
    task->kind=kind;
    if (kind>=0 && startup::preparation && task->has_lods() && !std::getenv("VIBE_NO_BOOT_PREFETCH")) {
        task->lods=startup::preparation->submit(3,24,[weak=std::weak_ptr(task)] {
            const auto keep=weak.lock();
            return keep ? build_mesh_lods_cached(reinterpret_cast<const Vertex*>(keep->verts.data()),keep->verts.size(),keep->idx.data(),keep->idx.size()) : MeshLods{};
        }).share();
    }
    return g;
}

// Packs what was staged since the last call, on a few workers; the answer is done when all of it is.
std::shared_future<void> VulkanEngine::pack_vehicle_parts() {
    if (!vehicle_stream_) vehicle_stream_ = std::make_shared<VehicleStream>();
    auto todo = std::make_shared<std::vector<std::shared_ptr<VehicleUpload>>>();
    for (auto& t : vehicle_uploads_) if (!t->packing.valid()) todo->push_back(t);
    auto done = std::make_shared<std::promise<void>>();
    const std::shared_future<void> all = done->get_future().share();
    for (auto& t : *todo) t->packing = all;
    if (todo->empty()) { done->set_value(); return all; }
    const int n = std::clamp(int(std::thread::hardware_concurrency()) / 3, 1, 5);
    auto next = std::make_shared<std::atomic<size_t>>(0);
    auto left = std::make_shared<std::atomic<int>>(n);
    for (int i = 0; i < n; ++i)
        vehicle_stream_->packers.push_back(std::async(std::launch::async, [todo, done, next, left] {
            for (size_t k; (k = next->fetch_add(1)) < todo->size();) {
                VehicleUpload& t = *(*todo)[k];
                t.kept->pack(t.verts, t.idx);
            }
            if (left->fetch_sub(1) == 1) done->set_value();
        }));
    return all;
}

bool VulkanEngine::vehicle_part_missing(const CastleMeshGpu& g) const {
    if (!g.vehicle_slot) return false;
    const uint32_t gen = vehicle_uploads_[g.vehicle_slot-1]->gen;
    return !gen || g.vehicle_gen != gen;
}

// Onto the card now, the version its kind wants (or what is ready). A part already there gets its other version beside it.
void VulkanEngine::upload_vehicle_parts(const std::vector<uint32_t>& ids) {
    std::vector<uint32_t> todo;
    VehicleStream& S = *vehicle_stream_;
    for (auto id : ids) if (id) {
        const auto& t = *vehicle_uploads_[id-1];
        if (!t.gen || (t.ready.there && !t.coming)) todo.push_back(id);
    }
    std::sort(todo.begin(), todo.end());
    todo.erase(std::unique(todo.begin(), todo.end()), todo.end());
    if (todo.empty()) return;
    // (needed now and not ready: made here, on all cores)
    std::vector<uint32_t> cold;
    for (auto id : todo) if (!vehicle_uploads_[id-1]->ready.there) cold.push_back(id);
    if (!cold.empty())
        jobs::parallel_for(int(cold.size()), 1, [&](int a, int b) {
            for (int i = a; i < b; ++i) {
                auto& t = *vehicle_uploads_[cold[size_t(i)]-1];
                t.ready = t.make(t.kind < 0 || S.whole[size_t(t.kind)]);
            }
        });
    std::vector<CastleMeshGpu> made;
    GpuAsyncBatch batch(device_,graphics_queue_,graphics_queue_family_);
    for (auto id : todo) {
        auto& t=*vehicle_uploads_[id-1];
        game::LevelMesh m=t.look;
        m.verts=std::move(t.ready.verts); m.idx=std::move(t.ready.idx);
        if (t.has_lods())
            stash_mesh_lods(reinterpret_cast<const Vertex*>(m.verts.data()),m.verts.size(),m.idx.data(),m.idx.size(),std::move(t.ready.lods));
        made.push_back(make_mesh_part(m));
        made.back().lod_whole=t.ready.whole_idx;
    }
    S.loads += todo.size();
    build_mesh_part_blas(made, true);      // (compacted once built: state/part_blas.h - the cars that draw it copy its blas_id: resolve_vehicle_part, car_damage.cpp use_car_geometry)
    const double now = vehicle_now();
    for (size_t i=0; i<made.size(); ++i) {
        auto& t=*vehicle_uploads_[todo[i]-1];
        if (t.gen) { t.next=made[i]; t.coming=true; t.coming_whole=t.ready.whole; S.coming.push_back(todo[i]); }
        else { jeep_owned_[t.owner]=made[i]; t.gen=++S.gen; t.whole=t.ready.whole; t.used=now; }
        t.ready={};
    }
}

void VulkanEngine::resolve_vehicle_part(CastleMeshGpu& g) {
    if (!vehicle_part_missing(g)) return;
    const auto id=g.vehicle_slot;
    const auto& task=*vehicle_uploads_[id-1];
    // An unexpected spawn, teleport or wreck must be complete on its
    // first draw, even when the speculative budget was exhausted.
    upload_vehicle_parts({id});
    const auto& src=jeep_owned_[task.owner];
    g.mesh=src.mesh;
    g.blas=src.blas; g.blas_buf=src.blas_buf; g.blas_alloc=src.blas_alloc; g.blas_addr=src.blas_addr;
    g.blas_id=src.blas_id; g.blas_live_gen=0;      // (the kind's structure is compacted: partblas::addr finds the copy by its number)
    g.relief=src.relief; g.uv_per_m=src.uv_per_m;
    if (g.tex_normal != car_plate::material) g.uv_scale=src.uv_scale;
    g.triplanar=src.triplanar; g.sway=src.sway; g.clean=src.clean; g.ssdm=src.ssdm;
    g.show_m=src.show_m; g.point_lamp=src.point_lamp;
    g.lod_levels=src.lod_levels; g.lod_whole=src.lod_whole;
    for (int i=0;i<g.lod_levels;++i) {
        g.lod_first[i]=src.lod_first[i]; g.lod_count[i]=src.lod_count[i]; g.lod_error[i]=src.lod_error[i];
    }
    g.lod_shown=g.lod_from=-2;
    g.vehicle_gen=task.gen;
}

// How much larger than in a picture 60 degrees high things are (a scope, binoculars; a wide screen's low picture).
float VulkanEngine::vehicle_zoom() const { return std::abs(current_frame_view_.proj[1][1])*std::tan(glm::radians(30.f)); }

// Which kind's geometry a car of the NPC world is shown with.
static int view_stream_kind(const npc::View& v) {
    static const int fire=vehicle_stream_kind("assets/crashtender");
    return v.look==npc::kFireLook ? fire : (v.style & npc::kCarBus) ? npc::kBus :
           (v.style & npc::kCarPolice) ? police_model_kind(v.look) : npc::car_show_kind(v.look);
}

// The miniatures: a kind's is asked for when its first car is there, from the packed copies, one kind at a time.
void VulkanEngine::make_car_miniatures() {
    VehicleStream& S = *vehicle_stream_;
    if (!S.mini_making.empty()) {
        auto& [kind, f] = S.mini_making.front();
        if (f.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        VehicleStream::MiniMade made = f.get();
        VehicleStream::Mini& M = S.mini[size_t(kind)];
        GpuAsyncBatch batch(device_, graphics_queue_, graphics_queue_family_);
        for (int p = 0; p < 2; ++p) {
            game::LevelMesh& m = made.mesh[p];
            if (m.idx.empty()) continue;
            M.lo[p] = glm::vec3(1e9f); M.hi[p] = glm::vec3(-1e9f);
            for (const auto& v : m.verts) { M.lo[p] = glm::min(M.lo[p], v.p); M.hi[p] = glm::max(M.hi[p], v.p); }
            stash_mesh_lods(reinterpret_cast<const Vertex*>(m.verts.data()), m.verts.size(), m.idx.data(), m.idx.size(), std::move(made.lods[p]));
            M.part[p] = make_mesh_part(m); M.part[p].car_mini = true;      // (no ray-tracing structure: beyond kDraw no ray needs it)
            M.has[p] = true;
            jeep_owned_.push_back(M.part[p]);
        }
        M.there = M.has[0] || M.has[1];
        S.mini_making.erase(S.mini_making.begin());
        return;
    }
    const auto ask = [&](const JeepState& J) {
        const int kind = vehicle_mini_kind(J.dir);
        if (kind < 0 || S.mini[size_t(kind)].asked) return false;
        struct Piece { std::shared_ptr<VehicleUpload> t; glm::vec3 at; bool paint; };
        std::vector<Piece> pieces;
        std::vector<glm::vec3> hubs;
        const float wr = J.wheel_radius, ww = std::max(J.wheel_width, 0.12f);
        size_t caps = J.n_body + 4 * J.n_wheel + J.n_steer + J.n_door[0] + J.n_door[1];
        for (int p = 3; p < car_damage::kPieces; ++p) caps += J.n_piece[p];
        size_t caps_end = caps;
        for (auto n : J.n_cap) caps_end += n;
        const size_t n = std::min(J.n_parts(), J.local.size());
        const size_t x0 = J.n_parts() - J.n_front - 2 * J.n_xaxle * J.n_xwheel, x1 = J.n_parts() - J.n_front;      // (the third axle's wheels: jeep_place)
        for (size_t i = 0; i < n; ++i) {
            const size_t w0 = J.n_body, w1 = w0 + 4 * J.n_wheel;
            if ((i >= w1 && i < w1 + J.n_steer) || (i >= caps && i < caps_end)) continue;      // (the steering wheel, the metal behind a piece)
            const uint32_t slot = jeep_draw_[J.draw_first + i].vehicle_slot;
            if (!slot) {
                if (i < w0 || (i < J.painted.size() && J.painted[i])) return false;      // (a dented one, with a body of its own: another car of the kind)
                continue;
            }
            const auto& t = vehicle_uploads_[slot-1];
            if (!t->packed()) return false;      // (later)
            glm::vec3 at(0.0f);
            if (i >= w0 && i < w1) at = J.wheel_pos[(i - w0) / J.n_wheel];
            else if (i >= x0 && i < x1) {
                const size_t k = (i - x0) / J.n_xwheel;
                at = J.wheel_pos[2 + k % 2] + glm::vec3(0.0f, 0.0f, J.xaxle_dz[k / 2]);
            }
            if (wr >= 0.08f && ((i >= w0 && i < w1) || (i >= x0 && i < x1))) {      // (a wheel: a cylinder, below)
                if (hubs.empty() || glm::distance(hubs.back(), at) > 0.01f) hubs.push_back(at);
                continue;
            }
            pieces.push_back({ t, at, i < J.painted.size() && J.painted[i] != 0 });
        }
        if (pieces.empty()) return false;
        S.mini[size_t(kind)].asked = true;
        S.mini_making.emplace_back(kind, std::async(std::launch::async, [kind, pieces, hubs, wr, ww] {
            const jobs::LowPriority low;
            VehicleStream::MiniMade out; out.kind = kind;
            for (int p = 0; p < 2; ++p) {
                std::vector<Vertex> v; std::vector<uint32_t> ix;
                glm::dvec3 colour(0.0); double area = 0.0;
                for (const auto& q : pieces) if (q.paint == (p == 0)) {
                    std::vector<game::LevelVertex> pv; std::vector<uint32_t> pi;
                    q.t->kept->unpack(pv, pi);
                    const uint32_t base = uint32_t(v.size());
                    double a = 0.0;
                    for (size_t i = 0; i + 2 < pi.size(); i += 3)
                        a += 0.5 * double(glm::length(glm::cross(pv[pi[i+1]].p - pv[pi[i]].p, pv[pi[i+2]].p - pv[pi[i]].p)));
                    const auto& L = q.t->look;
                    colour += a * glm::dvec3(L.tex_albedo == -3 ? glm::vec3(0.02f) : L.full_emissive ? glm::vec3(0.3f) : L.fallback);      // (a window from afar: dark)
                    area += a;
                    for (const auto& x : pv) { Vertex y; std::memcpy(&y, &x, sizeof(y)); y.position += q.at; v.push_back(y); }
                    for (uint32_t i : pi) ix.push_back(base + i);
                }
                std::vector<Vertex> mv; std::vector<uint32_t> mi;
                miniature_mesh(v, ix, size_t(vehicle_stream::kMiniTris / (p + 1)), mv, mi);
                if (p == 1) for (const glm::vec3& hub : hubs) {
                    constexpr int kSides = 12;
                    const float side = hub.x < 0.0f ? -1.0f : 1.0f;
                    const auto put = [&](const glm::vec3& q, const glm::vec3& nrm) { mi.push_back(uint32_t(mv.size())); mv.push_back({ hub + q, nrm, glm::vec2(0.0f) }); };
                    const auto tri = [&](glm::vec3 q0, glm::vec3 q1, glm::vec3 q2, glm::vec3 nrm) {
                        if (glm::dot(glm::cross(q1 - q0, q2 - q0), nrm) < 0.0f) std::swap(q1, q2);
                        put(q0, nrm); put(q1, nrm); put(q2, nrm);
                    };
                    for (int s = 0; s < kSides; ++s) {
                        const float a0 = 6.2831853f * float(s) / kSides, a1 = 6.2831853f * float(s + 1) / kSides, am = 0.5f * (a0 + a1), x = 0.5f * ww;
                        const glm::vec3 r0(0.0f, wr * std::cos(a0), wr * std::sin(a0)), r1(0.0f, wr * std::cos(a1), wr * std::sin(a1)), X(x, 0.0f, 0.0f), nr(0.0f, std::cos(am), std::sin(am));
                        tri(r0 - X, r1 - X, r1 + X, nr); tri(r0 - X, r1 + X, r0 + X, nr);
                        tri(X * side, r0 + X * side, r1 + X * side, glm::vec3(side, 0.0f, 0.0f));      // (the outer face; the inner is never seen)
                    }
                }
                game::LevelMesh& m = out.mesh[p];
                m.verts.resize(mv.size());
                if (!mv.empty()) std::memcpy(m.verts.data(), mv.data(), mv.size() * sizeof(Vertex));
                m.idx = std::move(mi);
                m.tex_albedo = m.tex_normal = -14;      // (matte; the skin's finish is the car's own)
                m.tint = m.fallback = area > 0.0 ? glm::vec3(colour / area) : glm::vec3(0.1f);
                if (p == 1) m.tint = m.fallback = glm::min(m.tint, glm::vec3(0.035f));      // (windows and tyres are what is seen of it, not the seats behind them)
                m.relief = 0.0f; m.clean = true;      // (no ground dust up its sides: as a car's own parts)
                if (!m.idx.empty()) out.lods[p] = build_mesh_lods(mv.data(), mv.size(), m.idx.data(), m.idx.size());
            }
            return out;
        }));
        return true;
    };
    for (const JeepState* c : jeep_all_) if (ask(*c)) return;
    for (const NpcCar& c : npc_cars_) if (ask(*c.car)) return;
}

// Its parts are all on the card (what no worker fetches - the metal behind a piece - does not count).
bool VulkanEngine::vehicle_parts_ready(const JeepState& J) const {
    const size_t end = std::min(J.draw_first + J.n_parts(), jeep_draw_.size());
    for (size_t i = J.draw_first; i < end; ++i)
        if (const uint32_t slot = jeep_draw_[i].vehicle_slot; slot && !vehicle_uploads_[slot-1]->gen && vehicle_uploads_[slot-1]->kind >= 0) return false;
    return true;
}

// Every car beyond kDraw as its miniature - and one beyond kBare until its parts are there: nothing far off is loaded in one frame. `instead`: which of jeep_draw_ are not to be drawn from their parts.
void VulkanEngine::show_car_miniatures(std::vector<uint8_t>& instead) {
    VehicleStream& S = *vehicle_stream_;
    instead.assign(jeep_draw_.size(), 0);
    S.far_out.clear();
    static const bool off = std::getenv("VIBE_NO_CAR_MINI") != nullptr;      // VIBE_NO_CAR_MINI=1: no car beyond the distance its parts are drawn to (to compare)
    if (S.far_recs.empty()) {
        S.far_recs.resize(2 * VehicleStream::kFarCars);
        for (uint32_t i = VehicleStream::kFarCars; i-- > 0;) S.far_free.push_back(i);
    }
    const glm::vec3 a = player_.eye_position(), b = current_frame_view_.eye_pos;
    const float zoom = vehicle_zoom();
    static const float nearer = [] { const char* e = std::getenv("VIBE_CAR_MINI_FROM"); const float r = e ? vehicle_stream::kDraw / std::max(1.0f, float(std::atof(e))) : 1.0f; return r * r; }();      // VIBE_CAR_MINI_FROM=<m>: cars as their miniatures from this distance on, instead of 300 m (to look at them)
    const auto near2 = [&](const glm::vec3& c) { return std::min(glm::dot(c - a, c - a), glm::dot(c - b, c - b)); };
    // one car: true, it is drawn (its two records placed)
    const auto show = [&](uintptr_t key, int kind, const glm::mat4& xf, const glm::vec3& paint, int finish) {
        if (kind < 0 || !S.mini[size_t(kind)].there) return false;
        auto it = S.far_cars.find(key);
        const bool known = it != S.far_cars.end() && it->second.seen + 1 >= frame_number_;
        if (it == S.far_cars.end()) {
            if (S.far_free.empty()) return false;
            it = S.far_cars.emplace(key, VehicleStream::Far{ S.far_free.back() }).first;
            S.far_free.pop_back();
        }
        VehicleStream::Far& F = it->second;
        const glm::vec3 step = glm::vec3(xf[3]) - glm::vec3(F.xf[3]);
        const glm::mat4 prev = known && glm::dot(step, step) < 100.0f ? F.xf : xf;      // (the engine's coordinates moved, or the car was put elsewhere)
        F.xf = xf; F.seen = frame_number_;
        const VehicleStream::Mini& M = S.mini[size_t(kind)];
        for (int p = 0; p < 2; ++p) if (M.has[p]) {
            CastleMeshGpu& g = S.far_recs[2 * F.rec + size_t(p)];
            if (!known || g.mesh.vertex_buffer != M.part[p].mesh.vertex_buffer) g = M.part[p];
            if (p == 0) { g.tint = g.fallback = paint; g.tex_albedo = g.tex_normal = finish; }
            g.xf = xf; g.xf_prev = prev;
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (int k = 0; k < 8; ++k) {
                const glm::vec3 w(xf * glm::vec4((k & 1) ? M.hi[p].x : M.lo[p].x, (k & 2) ? M.hi[p].y : M.lo[p].y, (k & 4) ? M.hi[p].z : M.lo[p].z, 1.0f));
                lo = glm::min(lo, w); hi = glm::max(hi, w);
            }
            g.bmin = lo; g.bmax = hi;
            S.far_out.push_back(&g);
        }
        return true;
    };
    const auto model = [&](const JeepState& J) {
        if (J.shuttle_slot >= 0 && !J.shuttle_hit) return;      // (a bus as it left the works: places/rocket.cpp draws it, this is only its body for the physics)
        if (J.st.body[3].y < -5000.0f || J.draw_first >= jeep_draw_.size()) return;
        const float d2 = near2(glm::vec3(J.st.body[3])) * nearer;
        const uintptr_t key = reinterpret_cast<uintptr_t>(&J);
        const auto it = S.far_cars.find(key);
        const bool far_off = vehicle_stream::mini(it != S.far_cars.end() && it->second.seen + 1 >= frame_number_, d2, zoom);
        const bool bare = !vehicle_stream::within(d2, vehicle_stream::kBare, 1.0f);
        if (!far_off && !bare) return;
        const bool ready = vehicle_parts_ready(J);
        if (!far_off && ready) return;
        const size_t end = std::min(J.draw_first + J.n_parts(), jeep_draw_.size());
        glm::vec3 paint(0.4f); int finish = -14;      // (as its skin is now: painted over, scorched)
        for (size_t i = 0; i < J.painted.size() && J.draw_first + i < end; ++i)
            if (J.painted[i]) { const auto& g = jeep_draw_[J.draw_first + i]; paint = g.fallback; finish = g.tex_albedo; break; }
        const bool gone = off || !vehicle_stream::mini_shown(d2 / nearer, zoom);
        const bool shown = !gone && show(key, vehicle_mini_kind(J.dir), J.st.body, paint, finish);
        if (gone || shown || !ready)      // (no miniature of it: its parts, when they are there)
            std::fill(instead.begin() + std::ptrdiff_t(J.draw_first), instead.begin() + std::ptrdiff_t(end), uint8_t(1));
    };
    for (const JeepState* c : jeep_all_) model(*c);
    static std::vector<uint8_t> lent;
    lent.assign(npc_views_.size(), 0);
    for (const NpcCar& c : npc_cars_) if (c.agent >= 0) {
        model(*c.car);
        if (size_t(c.agent) < lent.size()) lent[size_t(c.agent)] = 1;
    }
    if (!off) for (size_t i = 0; i < npc_views_.size(); ++i) {
        const npc::View& v = npc_views_[i];
        if (v.kind != npc::Kind::Car || v.hidden || lent[i] || (v.style & npc::kCarBus)) continue;      // (a bus has its own model at any distance: places/rocket.cpp)
        const float d2 = near2(v.pos);
        if (vehicle_stream::within(d2, vehicle_stream::kBare, 1.0f) || !vehicle_stream::mini_shown(d2, zoom)) continue;
        int finish = -6;
        const glm::vec3 paint = v.look == npc::kFireLook ? glm::vec3(.76f,.028f,.012f) :
            npc_paint_of(v.look, (v.style & npc::kCarPolice) != 0, (v.style & npc::kCarAmbulance) != 0, finish);
        show(uintptr_t(i) + 1, view_stream_kind(v), glm::translate(glm::mat4(1.0f), v.pos) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f)), paint, finish);
    }
    // (a place not used this frame is free again after a few: a frame in flight may still name it)
    if (frame_number_ % 16 == 0)
        std::erase_if(S.far_cars, [&](const auto& kv) {
            if (kv.second.seen + 8 > frame_number_) return false;
            S.far_free.push_back(kv.second.rec);
            return true;
        });
    if (static const bool lg = std::getenv("VIBE_LOG_CAR_STREAM") != nullptr; lg && frame_number_ % 300 == 0) {
        size_t kinds = 0, tris = 0;
        for (const auto& m : S.mini) if (m.there) { ++kinds; for (int p = 0; p < 2; ++p) if (m.has[p]) tris += m.part[p].mesh.index_count / 3; }
        log::infof("[cars] miniatures: %zu cars far off, %zu kinds made, %zu triangles a kind", S.far_cars.size(), kinds, kinds ? tris / kinds : 0);
    }
}

// The cars' parts to draw this frame, their geometry in and up to date.
void VulkanEngine::show_vehicle_parts(std::vector<const CastleMeshGpu*>& out) {
    const glm::vec3 a = player_.eye_position(), b = current_frame_view_.eye_pos;      // (either: in a travel's first frame the picture's eye is still the old one)
    const double now = vehicle_now();
    std::vector<uint32_t> missing, blunt;
    const float zoom = vehicle_zoom();
    VehicleStream& S = *vehicle_stream_;
    S.shown.fill(1e30f);
    show_car_miniatures(S.instead);
    out.insert(out.end(), S.far_out.begin(), S.far_out.end());
    const size_t first = out.size();
    for (auto& g : jeep_draw_) if (g.bmax.y > -5000.0f && !S.instead[size_t(&g - jeep_draw_.data())]) {
        const glm::vec3 c = 0.5f * (g.bmin + g.bmax);
        const float d2 = std::min(glm::dot(c - a, c - a), glm::dot(c - b, c - b));
        if (g.vehicle_slot) {
            VehicleUpload& t = *vehicle_uploads_[g.vehicle_slot-1];
            if (t.kind >= 0) S.shown[size_t(t.kind)] = std::min(S.shown[size_t(t.kind)], d2);
            if (t.gen && !t.whole && !t.no_far && vehicle_stream::whole_now(d2, 1.0f)) blunt.push_back(g.vehicle_slot);
            if (vehicle_part_missing(g)) missing.push_back(g.vehicle_slot);
            else t.used = now;
        }
        out.push_back(&g);
    }
    if (missing.empty() && blunt.empty()) return;
    for (size_t k = 0; k < S.whole.size(); ++k) S.whole[k] = S.whole[k] || vehicle_stream::whole(false, S.shown[k], zoom);      // (suddenly there, and near: the whole one at once)
    if (!blunt.empty()) {      // (the far version stands beside the player: out with it)
        std::sort(blunt.begin(), blunt.end()); blunt.erase(std::unique(blunt.begin(), blunt.end()), blunt.end());
        std::vector<CastleMeshGpu> dead;
        for (auto id : blunt) {
            auto& t = *vehicle_uploads_[id-1];
            if (t.coming && t.coming_whole) continue;      // (on its way already: a frame or two)
            if (t.coming) { dead.push_back(t.next); t.next = {}; t.coming = false; std::erase(S.coming, id); }
            dead.push_back(jeep_owned_[t.owner]); jeep_owned_[t.owner] = CastleMeshGpu{};
            t.gen = 0; if (!t.ready.whole) t.ready = {};
            missing.push_back(id);
        }
        S.frees += dead.size();
        if (!dead.empty()) destroy_mesh_parts(dead);
    }
    upload_vehicle_parts(missing);
    for (size_t i = first; i < out.size(); ++i) resolve_vehicle_part(const_cast<CastleMeshGpu&>(*out[i]));      // (all of them jeep_draw_'s)
}

// What no car showed for a while goes from the card; its packed copy stays.
void VulkanEngine::release_vehicle_parts(double now) {
    const auto& nearest = vehicle_stream_->nearest;
    const float zoom = vehicle_zoom();
    if (cdmg_) for (const auto& kv : cdmg_->cars) for (const auto& g : kv.second->orig)      // (a damaged car goes back to these when it is mended)
        if (g.vehicle_slot) vehicle_uploads_[g.vehicle_slot-1]->used = now;
    std::vector<CastleMeshGpu> dead;
    for (auto& tp : vehicle_uploads_) {
        VehicleUpload& t = *tp;
        const float near2 = t.kind >= 0 ? nearest.at(size_t(t.kind)) : 1e30f;
        // (unpacked for an upload that is not wanted any more: the kind went out of reach, or turned back)
        if (t.ready.there && (t.gen ? t.ready.whole == t.whole || (t.kind >= 0 && t.ready.whole != vehicle_stream_->whole[size_t(t.kind)]) : !vehicle_stream::within(near2, vehicle_stream::kFar, zoom))) t.ready = {};
        if (!vehicle_stream::give_back(t.gen != 0, t.kind >= 0, near2, zoom, now - t.used, double(vehicle_keep())) || !t.packed() || t.coming) continue;
        dead.push_back(jeep_owned_[t.owner]);
        jeep_owned_[t.owner] = CastleMeshGpu{};
        t.gen = 0; t.whole = false; t.ready = {};
    }
    if (dead.empty()) return;
    vehicle_stream_->frees += dead.size();
    if (static const bool lg = std::getenv("VIBE_LOG_CAR_STREAM") != nullptr; lg)      // VIBE_LOG_CAR_STREAM=1: the car kinds' geometry coming and going
        log::infof("[cars] stream: %zu parts given back (%zu loaded and %zu given back so far, of %zu)", dead.size(), vehicle_stream_->loads, vehicle_stream_->frees, vehicle_uploads_.size());
    destroy_mesh_parts(dead);      // (freed once the frames that may still use them are done)
}

bool VulkanEngine::stream_vehicle_parts(startup::FrameBudget& budget) {
    if (vehicle_uploads_.empty() || !vehicle_stream_) return false;
    VehicleStream& S = *vehicle_stream_;
    const double now = vehicle_now();
    if (frame_number_%8==0 || frame_number_<=1) {
        S.nearest.fill(1e30f);
        const auto eye=player_.eye_position();
        const auto see=[&](int k, glm::vec3 p) {
            if (unsigned(k)>=S.nearest.size()) return;
            const auto d=p-eye;
            S.nearest[size_t(k)]=std::min(S.nearest[size_t(k)],glm::dot(d,d));
            if (const int b=vehicle_base_kind(k); b>=0) S.nearest[size_t(b)]=std::min(S.nearest[size_t(b)],glm::dot(d,d));
        };
        // (the simulation sees vehicles outside the 700 m model pool: they are on their way)
        for (const auto& v:npc_views_) {
            if (v.kind!=npc::Kind::Car || v.hidden) continue;
            see(view_stream_kind(v), v.pos);
        }
        for (const JeepState* c : jeep_all_) if (c->posed) see(vehicle_stream_kind(c->dir), glm::vec3(c->st.body[3]));
    }
    const float zoom=vehicle_zoom();
    for (size_t k=0;k<S.nearest.size();++k) S.whole[k]=vehicle_stream::whole(S.whole[k],std::min(S.nearest[k],S.shown[k]),zoom) || vehicle_no_far();
    if (frame_number_%64==0) {
        for (const auto& t:vehicle_uploads_) if (!t->packing.valid()) { pack_vehicle_parts(); break; }      // (a car that was read during play)
        release_vehicle_parts(now);
    }
    // (what start-up read: the packed copy will do; not while the worker reads it; a few a frame - all at once was 40 ms)
    if (frame_number_>300 && !S.unpacking.valid())
        for (int n=0, tried=0; n<16 && tried<256; ++tried) {
            auto& t=vehicle_uploads_[S.dropping++%vehicle_uploads_.size()];
            if (t->raw() && t->packed()) { t->drop_raw(); ++n; }
        }
    // the other version is on the card: it takes over, the old one goes once the frames that use it are done
    if (!S.coming.empty()) {
        std::vector<CastleMeshGpu> dead;
        std::erase_if(S.coming,[&](uint32_t id) {
            auto& t=*vehicle_uploads_[id-1];
            if (partblas::pending(t.next) || gpu_async_as_pending(uint64_t(t.next.mesh.vertex_buffer)) || gpu_async_as_pending(uint64_t(t.next.mesh.index_buffer))) return false;
            dead.push_back(jeep_owned_[t.owner]);
            jeep_owned_[t.owner]=t.next; t.next={};
            t.gen=++S.gen; t.whole=t.coming_whole; t.coming=false;
            return true;
        });
        S.frees+=dead.size();
        if (!dead.empty()) destroy_mesh_parts(dead);
    }
    if (frame_number_>120) make_car_miniatures();
    if (S.unpacking.valid() && S.unpacking.wait_for(std::chrono::seconds(0))==std::future_status::ready)
        for (auto& u:S.unpacking.get()) 
            if (!u.task->ready.there && !(u.task->gen && u.task->whole==u.made.whole)) u.task->ready=std::move(u.made);      // (the same version again: it has no far one)
    // WANTED: not there at all, or there in the other version (never for the metal behind a piece: kind -1)
    std::vector<uint32_t> want;
    for (size_t i=0;i<vehicle_uploads_.size();++i) {
        const auto& t=*vehicle_uploads_[i];
        if (t.kind<0 || t.coming) continue;
        const bool whole=S.whole[size_t(t.kind)];
        if (vehicle_stream::fetch(t.gen!=0,true,S.nearest[size_t(t.kind)],zoom) || (t.gen && t.whole!=whole && !t.no_far)) want.push_back(uint32_t(i+1));
    }
    if (want.empty()) return false;
    std::stable_sort(want.begin(),want.end(),[&](uint32_t a,uint32_t b) {
        return S.nearest[size_t(vehicle_uploads_[a-1]->kind)]<S.nearest[size_t(vehicle_uploads_[b-1]->kind)]; });
    std::vector<uint32_t> ids;
    std::vector<std::pair<std::shared_ptr<VehicleUpload>,bool>> unpack;
    bool room=budget.limit>0;
    for (auto id:want) {
        const auto& t=vehicle_uploads_[id-1];
        const bool whole=S.whole[size_t(t->kind)];
        if (t->ready.there && t->ready.whole!=whole && !t->no_far) t->ready={};      // (made for the other wish: the car turned round)
        if (!t->ready.there) { if (unpack.size()<96) unpack.push_back({t,whole}); continue; }
        if (room && (room=budget.take(t->ready.verts.size()*sizeof(Vertex)+t->ready.idx.size()*sizeof(uint32_t)))) ids.push_back(id);
    }
    if (!unpack.empty() && !S.unpacking.valid())
        S.unpacking=std::async(std::launch::async,[unpack] {
            const jobs::LowPriority low;
            std::vector<VehicleStream::Unpacked> out;
            for (const auto& [t,whole]:unpack) out.push_back({t,t->make(whole)});
            return out;
        });
    upload_vehicle_parts(ids);
    return true;
}

void VulkanEngine::init_jeep() {
    g_mesh_file_cache_on = true;
    // The map is known now. Decode the two unique bodies while the regular
    // cars are loading. They are registered last to keep existing slot IDs.
    const bool tower_vans = places::home().find("tower") && !animlab_active();
    if (tower_vans && startup::preparation && !std::getenv("VIBE_NO_BOOT_PREFETCH")) {
        for (const auto& model : coastal_vans::cars) prefetch_vehicle_body(model.dir);
    }
    if (JeepState* c = jeep_load("assets/jeep", "jeep.json")) {
        c->tune.com_height = 0.54f; c->tune.front_weight = 0.52f;
        c->tune.grip = 0.90f; c->tune.drag = 0.75f;                 // (all-terrain tyres, a brick in the wind)
        // (2026-12-05, test_car_limits [car_top]: 210 Nm, 70 kW, and a short axle - 5.6 - that runs out of revs at
        //  124 km/h in top; 0-100 in 13 s. It had the default 310 Nm and 4.4: 158 km/h at its red line)
        c->tune.engine_torque = 210.0f; c->tune.final_drive = 5.6f;
        // (a flat four of the old kind: pulls from low down, done by 4600; a slow, sure box)
        c->tune.engine_idle_rpm = 800.0f; c->tune.torque_peak = 0.35f;
        c->tune.shift_up_full = 0.90f; c->tune.shift_up_easy = 0.50f; c->tune.shift_down_easy = 0.26f; c->tune.shift_down_full = 0.42f;
        c->tune.shift_time = 0.35f; c->tune.engine_loudness = 0.80f;
        jeep_all_.push_back(c);
    }
    // The others: a kind (its folder and what it drives like) in one or more colours.
    // (`finish`: the paint's material - -6 gloss over solid paint, -13 gloss over metallic flakes, -14 matte,
    //  -15 a work vehicle's dulled coat)
    auto add = [&](const char* dir, car_colour::Factory paint, const std::function<void(PhysicsWorld::VehicleDesc&)>& tune, float legs, int finish = -6,
                   car_access::Mode lock = car_access::Mode::Open, int cup_bay = -1) -> JeepState* {
        JeepState* c = jeep_load(dir, "car.json", &paint.key, [&](JeepState& j){
            j.cup_bay=cup_bay;
            tune(j.tune);
        });
        if (!c) return nullptr;
        for (size_t i = 0; i < c->painted.size(); ++i)
            if (c->painted[i]) {
                auto& g=jeep_draw_[c->draw_first+i];
                g.tint=g.fallback=paint.tint;
                const auto coat=cup_bay>=0 ? car_paint::livery(finish,true):car_paint::Finish{finish,finish};
                g.tex_albedo=coat.albedo;
                g.tex_normal=coat.normal;
            }
        if (legs >= 0.0f) c->legs = legs;
        c->access = lock;
        jeep_all_.push_back(c);
        return c;
    };
    // The sports car, hatchback and roadster have taller top gears so road load
    // brings acceleration to zero before the limiter on the flat (test_car_limits).
    // A mid-engined sports car: low, stiff, rear-wheel drive. A flat-plane V8 that revs to 9000,
    // pulls hardest high up and is held to 8600 before the box - fast, a tenth of a second - changes.
    auto sports = [](PhysicsWorld::VehicleDesc& t) {
        t.rear_engine=true;
        t.mass = 1480.0f; t.com_height = 0.40f; t.front_weight = 0.42f;
        t.front_drive = 0.0f;
        t.gears = { 3.08f, 2.19f, 1.63f, 1.29f, 1.03f, 0.78f };
        t.engine_torque = 610.0f; t.engine_max_rpm = 9000.0f; t.final_drive = 4.2f;
        t.engine_idle_rpm = 1000.0f; t.engine_inertia = 0.20f; t.torque_peak = 0.68f;
        t.shift_up_full = 0.955f; t.shift_up_easy = 0.40f; t.shift_down_easy = 0.20f; t.shift_down_full = 0.45f;
        t.shift_time = 0.11f; t.engine_loudness = 1.0f;
        t.suspension_rest = 0.20f; t.suspension_travel_up = 0.07f; t.suspension_travel_down = 0.08f;
        t.suspension_hz = 2.3f; t.suspension_damping = 0.62f; t.antiroll = 9000.0f;
        t.max_steer = 0.50f; t.brake_torque = 4200.0f; t.handbrake_torque = 6500.0f;
        t.grip = 1.30f; t.wheel_mass = 20.0f;
        t.downforce = 1.9f; t.drag = 0.45f;
    };
    // An executive saloon: heavy, soft; most of its power to the rear. A four-cylinder that is
    // hardly heard: it changes up early and smoothly and only revs out when the pedal is down.
    auto saloon = [](PhysicsWorld::VehicleDesc& t) {
        t.mass = 1750.0f; t.com_height = 0.52f; t.front_weight = 0.54f;
        t.front_drive = 0.30f;
        t.gears = { 3.50f, 2.10f, 1.45f, 1.10f, 0.90f, 0.74f };
        // (2026-12-05, test_car_limits [car_top]: 285 Nm high up - 150 kW - and a shorter axle, 5.5, so that it runs out
        //  of revs at 204 km/h in sixth; 0-100 in 8.1 s. With 430 Nm, 212 kW, on 3.5 nothing but the air held it: 287)
        t.engine_torque = 285.0f; t.engine_max_rpm = 6500.0f; t.final_drive = 5.5f;
        t.engine_idle_rpm = 750.0f; t.engine_inertia = 0.30f; t.torque_peak = 0.60f;
        t.shift_up_full = 0.92f; t.shift_up_easy = 0.34f; t.shift_down_easy = 0.17f; t.shift_down_full = 0.42f;
        t.shift_time = 0.28f; t.engine_loudness = 0.42f;
        t.suspension_rest = 0.24f; t.suspension_travel_up = 0.09f; t.suspension_travel_down = 0.10f;
        t.suspension_hz = 1.5f; t.suspension_damping = 0.58f; t.antiroll = 5500.0f;
        t.max_steer = 0.55f; t.brake_torque = 3400.0f; t.handbrake_torque = 5600.0f;
        t.grip = 1.08f; t.downforce = 0.35f; t.drag = 0.38f;
    };
    // A pickup: tall, heavy at the front, long travel, four-wheel drive. A big V6 that pulls from
    // idle and is done by 4800; a slow box that changes early.
    auto pickup = [](PhysicsWorld::VehicleDesc& t) {
        t.mass = 2150.0f; t.com_height = 0.70f; t.front_weight = 0.57f;
        t.front_drive = 0.40f;
        t.gears = { 3.80f, 2.30f, 1.50f, 1.10f, 0.85f };
        t.engine_torque = 520.0f; t.engine_max_rpm = 4800.0f; t.final_drive = 3.9f;
        t.engine_idle_rpm = 650.0f; t.engine_inertia = 0.50f; t.torque_peak = 0.38f;
        t.shift_up_full = 0.90f; t.shift_up_easy = 0.46f; t.shift_down_easy = 0.24f; t.shift_down_full = 0.40f;
        t.shift_time = 0.40f; t.engine_loudness = 0.85f;
        t.suspension_rest = 0.30f; t.suspension_travel_up = 0.13f; t.suspension_travel_down = 0.16f;
        t.suspension_hz = 1.5f; t.suspension_damping = 0.55f; t.antiroll = 3600.0f;
        t.max_steer = 0.56f; t.brake_torque = 3600.0f; t.handbrake_torque = 6200.0f;
        t.wheel_mass = 28.0f;
        t.grip = 0.97f; t.drag = 0.80f;
    };
    add("assets/sportscar", {{.62f,.022f,.018f},car_colour::scarlet}, sports, 1.0f);
    add("assets/saloon",    {{.20f,.21f,.23f},car_colour::titanium}, saloon, -1.f, -13);
    add("assets/pickup",    {{.72f,.72f,.70f},car_colour::pearl}, pickup, -1.f, -13);
    add("assets/strada", {{.086f,.112f,.156f},car_colour::slate}, [&](auto& t) {
        sports(t);
        t.mass=1360.f; t.engine_torque=498.f; t.final_drive=4.46f;
        t.shift_time=.19f; t.grip=1.22f; t.downforce=1.2f; t.drag=.47f;
    },-1.f,-13,car_access::Mode::Hackable);
    add("assets/saloon",    {{.025f,.045f,.11f},car_colour::midnight}, saloon, -1.f, -13, car_access::Mode::Locked);
    add("assets/pickup",    {{.045f,.10f,.065f},car_colour::pine}, pickup, -1.f, -6, car_access::Mode::Hackable);
    auto* lookout_saloon = add("assets/saloon", {{.70f,.70f,.68f},car_colour::champagne}, saloon, -1.f, -13);
    // SIX MORE KINDS (2026-11-27; models by tools/<kind>/make_<kind>.py, sounds baked per kind -
    // docs/ARCHITECTURE.md "Six more kinds of car"). Each drives like what it is.
    // A compact hatchback: light, front-wheel drive, a free-revving five-cylinder; nimble.
    auto hatchback = [](PhysicsWorld::VehicleDesc& t) {
        t.mass = 1250.0f; t.com_height = 0.50f; t.front_weight = 0.61f;
        t.front_drive = 1.0f;
        t.gears = { 3.60f, 2.10f, 1.45f, 1.10f, 0.89f, 0.69f };
        t.engine_torque = 330.0f; t.engine_max_rpm = 6600.0f; t.final_drive = 4.0f;
        t.engine_idle_rpm = 850.0f; t.engine_inertia = 0.22f; t.torque_peak = 0.55f;
        t.shift_up_full = 0.94f; t.shift_up_easy = 0.40f; t.shift_down_easy = 0.20f; t.shift_down_full = 0.45f;
        t.shift_time = 0.22f; t.engine_loudness = 0.62f;
        t.suspension_rest = 0.22f; t.suspension_travel_up = 0.08f; t.suspension_travel_down = 0.09f;
        t.suspension_hz = 1.9f; t.suspension_damping = 0.60f; t.antiroll = 6500.0f;
        t.max_steer = 0.58f; t.brake_torque = 3000.0f; t.handbrake_torque = 5000.0f;
        t.grip = 1.12f; t.wheel_mass = 18.0f; t.downforce = 0.30f; t.drag = 0.36f;
    };
    // An estate: a long, calm family car; most of its power to the rear; a smooth straight six.
    auto estate = [](PhysicsWorld::VehicleDesc& t) {
        t.mass = 1700.0f; t.com_height = 0.53f; t.front_weight = 0.55f;
        t.front_drive = 0.40f;
        t.gears = { 3.50f, 2.10f, 1.45f, 1.10f, 0.90f, 0.74f };
        t.engine_torque = 450.0f; t.engine_max_rpm = 6000.0f; t.final_drive = 3.4f;
        t.engine_idle_rpm = 700.0f; t.engine_inertia = 0.30f; t.torque_peak = 0.45f;
        t.shift_up_full = 0.92f; t.shift_up_easy = 0.36f; t.shift_down_easy = 0.18f; t.shift_down_full = 0.42f;
        t.shift_time = 0.30f; t.engine_loudness = 0.55f;
        t.suspension_rest = 0.25f; t.suspension_travel_up = 0.09f; t.suspension_travel_down = 0.11f;
        t.suspension_hz = 1.45f; t.suspension_damping = 0.58f; t.antiroll = 5000.0f;
        t.max_steer = 0.55f; t.brake_torque = 3400.0f; t.handbrake_torque = 5600.0f;
        t.grip = 1.04f; t.downforce = 0.25f; t.drag = 0.36f;
    };
    // An SUV: tall, heavy, four-wheel drive, a V6; leans in a bend, long travel.
    auto suv = [](PhysicsWorld::VehicleDesc& t) {
        t.mass = 2200.0f; t.com_height = 0.72f; t.front_weight = 0.55f;
        t.front_drive = 0.45f;
        t.gears = { 4.20f, 2.50f, 1.60f, 1.20f, 1.00f, 0.80f };
        t.engine_torque = 560.0f; t.engine_max_rpm = 5400.0f; t.final_drive = 3.7f;
        t.engine_idle_rpm = 700.0f; t.engine_inertia = 0.40f; t.torque_peak = 0.42f;
        t.shift_up_full = 0.90f; t.shift_up_easy = 0.44f; t.shift_down_easy = 0.22f; t.shift_down_full = 0.42f;
        t.shift_time = 0.32f; t.engine_loudness = 0.70f;
        t.suspension_rest = 0.30f; t.suspension_travel_up = 0.12f; t.suspension_travel_down = 0.14f;
        t.suspension_hz = 1.4f; t.suspension_damping = 0.56f; t.antiroll = 6000.0f;
        t.max_steer = 0.55f; t.brake_torque = 3800.0f; t.handbrake_torque = 6000.0f;
        t.wheel_mass = 26.0f; t.grip = 1.0f; t.drag = 0.62f;
    };
    // A panel van: tall, heavy at the back when loaded, rear-wheel drive, a lumpy V6 that is done
    // by 4800 and a slow box; a brick in the wind.
    auto van = [](PhysicsWorld::VehicleDesc& t) {
        t.mass = 2400.0f; t.com_height = 0.85f; t.front_weight = 0.50f;
        t.front_drive = 0.0f;
        t.gears = { 4.00f, 2.30f, 1.50f, 1.00f, 0.80f };
        t.engine_torque = 430.0f; t.engine_max_rpm = 4800.0f; t.final_drive = 4.1f;
        t.engine_idle_rpm = 650.0f; t.engine_inertia = 0.50f; t.torque_peak = 0.36f;
        t.shift_up_full = 0.88f; t.shift_up_easy = 0.48f; t.shift_down_easy = 0.26f; t.shift_down_full = 0.42f;
        t.shift_time = 0.45f; t.engine_loudness = 0.75f;
        t.suspension_rest = 0.26f; t.suspension_travel_up = 0.11f; t.suspension_travel_down = 0.12f;
        t.suspension_hz = 1.6f; t.suspension_damping = 0.55f; t.antiroll = 4500.0f;
        t.max_steer = 0.58f; t.brake_torque = 3600.0f; t.handbrake_torque = 5500.0f;
        t.wheel_mass = 24.0f; t.grip = 0.92f; t.drag = 0.95f;
    };
    // A vintage roadster: light, soft and under-damped, thin tyres, drum brakes, a straight six
    // and four gears.
    auto roadster = [](PhysicsWorld::VehicleDesc& t) {
        t.mass = 1050.0f; t.com_height = 0.45f; t.front_weight = 0.50f;
        t.front_drive = 0.0f;
        t.gears = { 3.30f, 2.00f, 1.35f, 0.90f };
        t.engine_torque = 290.0f; t.engine_max_rpm = 6800.0f; t.final_drive = 3.9f;
        t.engine_idle_rpm = 800.0f; t.engine_inertia = 0.25f; t.torque_peak = 0.60f;
        t.shift_up_full = 0.94f; t.shift_up_easy = 0.45f; t.shift_down_easy = 0.22f; t.shift_down_full = 0.45f;
        t.shift_time = 0.35f; t.engine_loudness = 0.85f;
        t.suspension_rest = 0.22f; t.suspension_travel_up = 0.09f; t.suspension_travel_down = 0.10f;
        t.suspension_hz = 1.5f; t.suspension_damping = 0.45f; t.antiroll = 3000.0f;
        t.max_steer = 0.55f; t.brake_torque = 2600.0f; t.handbrake_torque = 4200.0f;
        t.grip = 0.95f; t.wheel_mass = 16.0f; t.downforce = 0.0f; t.drag = 0.62f;
    };
    // A light military truck: five tonnes, four-wheel drive, a big-block V8 that pulls from idle,
    // very low gears, a slow box; tall on long springs.
    auto truck = [](PhysicsWorld::VehicleDesc& t) {
        t.mass = 5200.0f; t.com_height = 1.05f; t.front_weight = 0.55f;
        t.front_drive = 0.50f;
        t.gears = { 6.00f, 3.50f, 2.10f, 1.40f, 1.00f };
        // (2026-12-05, test_car_limits [car_top]: 430 Nm, 136 kW - it had 1250, 396 kW, and did 182 km/h - on an axle that
        //  runs out of revs at 105 in fifth, 8.5; 0-100 in 26 s)
        t.engine_torque = 430.0f; t.engine_max_rpm = 4400.0f; t.final_drive = 8.5f;
        t.engine_idle_rpm = 600.0f; t.engine_inertia = 0.90f; t.torque_peak = 0.35f;
        t.shift_up_full = 0.88f; t.shift_up_easy = 0.50f; t.shift_down_easy = 0.28f; t.shift_down_full = 0.42f;
        t.shift_time = 0.60f; t.engine_loudness = 1.0f;
        t.suspension_rest = 0.35f; t.suspension_travel_up = 0.16f; t.suspension_travel_down = 0.18f;
        t.suspension_hz = 1.3f; t.suspension_damping = 0.50f; t.antiroll = 12000.0f;
        t.max_steer = 0.52f; t.brake_torque = 9000.0f; t.handbrake_torque = 12000.0f;
        t.wheel_mass = 70.0f; t.grip = 0.90f; t.drag = 1.40f;
    };
    add("assets/hatchback", {{.05f,.18f,.55f},car_colour::lapis}, hatchback, -1.f, -13);
    add("assets/estate",    {{.12f,.16f,.14f},car_colour::eucalyptus}, estate, -1.f, -13);
    add("assets/suv",       {{.78f,.78f,.76f},car_colour::frost}, suv, -1.f, -13);
    add("assets/van",       {{.80f,.80f,.78f},car_colour::porcelain}, van, -1.f);
    add("assets/roadster",  {{.085f,.10f,.055f},car_colour::olive}, roadster, -1.f, -14);
    add("assets/truck",     { 0.10f, 0.12f, 0.06f }, truck, -1.0f, -15);
    // THE MUSCLE CAR (2026-12-03, the owner: "make american muscle car"; tools/muscle/make_muscle.py). A big
    // pushrod V8 over the front wheels, a four-speed box, all of it to a live rear axle on narrow-for-the-power
    // tyres: 640 Nm from low down, done by 6000. Nose-heavy and soft, so it leans, squats and - with the
    // throttle down in a bend - steps its tail out; the traction control lets its wheels spin further than the
    // others' (jeep_tick, "Traction control"). Brakes of its time. After the tipper: the cars before it keep their numbers.
    auto muscle = [](PhysicsWorld::VehicleDesc& t) {
        t.mass = 1620.0f; t.com_height = 0.50f; t.front_weight = 0.56f;
        t.front_drive = 0.0f;
        // (2026-12-04: the close-ratio four-speed and a longer axle - 2.20 x 3.31 where it was 2.52 x 3.55: a fifth
        //  less at the tyres in first, which they could not use anyway; first runs to 105 km/h; 600 Nm)
        t.gears = { 2.20f, 1.64f, 1.28f, 1.00f };
        // (2026-12-05: 490 Nm, 229 kW on a taller axle, 2.90, and its own drag - CdA 0.95 m2 - for 243 km/h, held by the
        //  air; with 3.31 it ran into its red line at 228)
        t.engine_torque = 490.0f; t.engine_max_rpm = 6000.0f; t.final_drive = 2.90f;
        if (std::getenv("VIBE_OLD_MUSCLE")) { t.gears = { 2.52f, 1.88f, 1.46f, 1.00f }; t.engine_torque = 640.0f; t.final_drive = 3.55f; }
        t.engine_idle_rpm = 750.0f; t.engine_inertia = 0.34f; t.torque_peak = 0.50f;
        t.shift_up_full = 0.93f; t.shift_up_easy = 0.42f; t.shift_down_easy = 0.20f; t.shift_down_full = 0.42f;
        t.shift_time = 0.30f; t.engine_loudness = 1.0f;
        t.suspension_rest = 0.24f; t.suspension_travel_up = 0.09f; t.suspension_travel_down = 0.10f;
        t.suspension_hz = 1.55f; t.suspension_damping = 0.50f; t.antiroll = 3800.0f;
        t.max_steer = 0.56f; t.brake_torque = 3000.0f; t.handbrake_torque = 6000.0f;
        t.grip = 1.00f; t.wheel_mass = 24.0f;
        t.downforce = 0.10f; t.drag = 0.58f;
    };
    add("assets/ambulance", { 0.86f, 0.86f, 0.84f }, van, -1.0f);       // (2026-12-01: the hospital's - npc/medic.h; the van with its kit, it drives like one)
    // (2026-12-10, the owner: "the hospital has no vehicles (no ambulance parked)" - the service's ten stand in their shed
    //  behind the building. This one, the players', stood in the launch site's car park: it stands before the emergency
    //  wing now, beside the island, clear of the ambulances' ways - hospital.col `in` / `stop` / `out`.)
    if (!jeep_all_.empty() && jeep_all_.back()->dir == "assets/ambulance" && places::home().find("hospital")) {
        const glm::vec3 at = places::home().origin("hospital");
        g_spot_cars.push_back({ jeep_all_.back(), glm::vec3(at.x + 38.6f, at.z - 16.5f, 3.14159265f) });      // (nose south, toward the way in)
    }
    // (2026-12-01: the quarry's tipper - npc/quarry.h; the truck's cab and chassis with a tipper body, a slow-revving
    //  straight-six diesel - its sound the bus's, 600 - 2800 rpm - and a long box, heavier than the truck)
    add("assets/tipper", { 0.85f, 0.40f, 0.05f }, [&](PhysicsWorld::VehicleDesc& t) {
        truck(t);
        t.mass = 7500.0f; t.front_drive = 0.0f;
        t.gears = { 7.20f, 4.40f, 2.80f, 1.85f, 1.30f, 1.00f };
        // (2026-12-05: 800 Nm, 170 kW - a 7.5 t lorry's; it had 1600, 340 kW; 0-100 in 30 s, 102 km/h at its red line)
        t.engine_torque = 800.0f; t.engine_max_rpm = 2800.0f; t.engine_idle_rpm = 600.0f; t.final_drive = 5.6f;
        t.torque_peak = 0.45f; t.shift_time = 0.75f;
    }, -1.0f, -15);
    add("assets/muscle", {{.78f,.20f,.02f},car_colour::ember}, muscle, -1.f);
    auto* lookout_muscle = add("assets/muscle", {{.030f,.032f,.036f},car_colour::carbon}, muscle, -1.f, -13);
    // (2026-12-01: the shuttle bus as a players' car - tools/bus/make_bus.py writes its car folder. 12.5 t on four
    //  wheels, rear-driven, a slow long box; it sounds as the bus's engine set. Loaded here so it is tuned with the
    //  others below, then taken out of jeep_all_: the prototype for traffic collisions and taken buses - bus_model_)
    add("assets/bus", { 0.93f, 0.94f, 0.95f }, [&](PhysicsWorld::VehicleDesc& t) {
        t.rear_engine=true;
        truck(t);
        t.mass = 12500.0f; t.front_drive = 0.0f; t.com_height = 1.00f; t.front_weight = 0.50f;
        t.gears = { 6.50f, 3.90f, 2.50f, 1.70f, 1.25f, 1.00f };
        t.engine_torque = 2600.0f; t.engine_max_rpm = 2800.0f; t.engine_idle_rpm = 600.0f; t.final_drive = 5.4f;
        t.torque_peak = 0.40f; t.shift_time = 0.70f; t.engine_inertia = 1.2f;
        t.max_steer = 0.58f; t.brake_torque = 16000.0f; t.handbrake_torque = 20000.0f;
        t.wheel_mass = 90.0f; t.grip = 0.92f; t.drag = 2.2f;
    }, -1.0f);
    // THE BANGER (2026-12-04, the owner: a car for banger / dirt-oval racing; tools/banger/make_banger.py,
    // engine/banger.h, docs/ARCHITECTURE.md "The banger"). A stripped late-seventies two-door saloon: a rough
    // pushrod V8 with open side pipes, short four-speed gearing, all of it to a limited-slip rear axle on dirt
    // tyres; raised, soft and long in travel (its cage row: npc/car_handling.h); a strong handbrake that turns it.
    // One model, a livery a json (its paint here, its race number in the file). After the bus: the cars before
    // it keep their numbers. Where they stand: assets/banger/spawns.txt (jeep_tick, "THE BANGERS' PLACES").
    {
        auto banger = [](PhysicsWorld::VehicleDesc& t) {
            t.mass = 1380.0f; t.com_height = 0.55f; t.front_weight = 0.53f;
            t.front_drive = 0.0f;
            t.gears = { 2.64f, 1.75f, 1.30f, 1.00f };
            // (2026-12-05, test_car_limits [car_top]: 280 Nm, 139 kW - a smog-era V8's; it had 470, 233 kW - on a shorter
            //  axle, 4.10, that runs out of revs at 179 km/h in top; 0-100 in 7.3 s)
            t.engine_torque = 280.0f; t.engine_max_rpm = 6200.0f; t.final_drive = 4.10f;
            t.engine_idle_rpm = 850.0f; t.engine_inertia = 0.28f; t.torque_peak = 0.55f;
            t.shift_up_full = 0.95f; t.shift_up_easy = 0.45f; t.shift_down_easy = 0.22f; t.shift_down_full = 0.45f;
            t.shift_time = 0.22f; t.engine_loudness = 1.0f;
            t.suspension_rest = 0.28f; t.suspension_travel_up = 0.15f; t.suspension_travel_down = 0.10f;
            t.suspension_hz = 1.35f; t.suspension_damping = 0.46f; t.antiroll = 3000.0f;
            t.max_steer = 0.60f; t.brake_torque = 3200.0f; t.handbrake_torque = 7500.0f;
            t.grip = 1.00f; t.wheel_mass = 20.0f;
            t.downforce = 0.0f; t.drag = 0.55f;
        };
        struct Livery { int number; glm::vec3 paint; int finish; };
        const Livery liveries[] = {
            { 7,  { 0.80f, 0.30f, 0.03f }, -14 },         // (rusty orange, flat)
            { 23, { 0.10f, 0.30f, 0.62f }, -6 },          // (mid blue)
            { 41, { 0.84f, 0.70f, 0.06f }, -14 },         // (yellow, flat)
            { 88, { 0.07f, 0.30f, 0.12f }, -6 },          // (racing green)
        };
        for (const Livery& L : liveries) {
            glm::vec3 paint = L.paint;
            JeepState* c = jeep_load("assets/banger", "car_" + std::to_string(L.number) + ".json", &paint, [&](JeepState& j){ banger(j.tune); });
            if (!c) continue;
            for (size_t i = 0; i < c->painted.size(); ++i)
                if (c->painted[i]) { CastleMeshGpu& g = jeep_draw_[c->draw_first + i]; g.tex_albedo = g.tex_normal = L.finish; }
            jeep_all_.push_back(c);
        }
        // THE HILL TRACK'S PULL-OUT (2026-12-04, the owner: "also park some of those new dirt cars and jeep there"):
        // four more players' cars - enterable, driven, solid and sent over the network as every players' car is -
        // that stand in the pull-out by the owner's spot on the hill track (highway::hill_pullout; jeep_tick, "THE
        // HILL TRACK'S CARS"): a second jeep, two bangers and a pickup, all in dull, dusty paint (-15: a work
        // vehicle's dulled coat). After every other car: the ones before keep their numbers.
        if (!std::getenv("VIBE_NO_HILL_TRACK")) {
            glm::vec3 olive(0.24f, 0.24f, 0.15f);
            if (JeepState* c = jeep_load("assets/jeep", "jeep.json", &olive)) {
                for (size_t i = 0; i < c->painted.size(); ++i)
                    if (c->painted[i]) { CastleMeshGpu& g = jeep_draw_[c->draw_first + i]; g.tex_albedo = g.tex_normal = -15; }
                if (!jeep_all_.empty() && jeep_all_[0]->dir == c->dir) c->tune = jeep_all_[0]->tune;
                jeep_all_.push_back(c); g_hill_cars.push_back(c);
            }
            const Livery dusty[] = { { 7, { 0.42f, 0.24f, 0.10f }, -15 }, { 41, { 0.46f, 0.40f, 0.20f }, -15 } };      // (the orange and the yellow, faded and dusty)
            for (const Livery& L : dusty) {
                glm::vec3 paint = L.paint;
                JeepState* c = jeep_load("assets/banger", "car_" + std::to_string(L.number) + ".json", &paint, [&](JeepState& j){ banger(j.tune); });
                if (!c) continue;
                for (size_t i = 0; i < c->painted.size(); ++i)
                    if (c->painted[i]) { CastleMeshGpu& g = jeep_draw_[c->draw_first + i]; g.tex_albedo = g.tex_normal = L.finish; }
                jeep_all_.push_back(c); g_hill_cars.push_back(c);
            }
            const size_t before = jeep_all_.size();
            add("assets/pickup", { 0.36f, 0.31f, 0.24f }, pickup, -1.0f, -15);      // (a farm pickup, the colour of the track's dust)
            if (jeep_all_.size() > before) g_hill_cars.push_back(jeep_all_.back());
        }
    }
    // (2026-12-05, the owner: "there is only one jeep. make it more common": a third jeep, sand-coloured, with the
    //  pavilion's cars - and a third of the SUVs of the traffic, the car parks and the commuters are jeeps now:
    //  npc/car_kinds.h kJeep. After every other car: the ones before keep their numbers.)
    if (!std::getenv("VIBE_NO_MORE_JEEPS")) {      // VIBE_NO_MORE_JEEPS=1: no third players' jeep (the SUVs shown as jeeps stay)
        glm::vec3 sand(0.55f, 0.47f, 0.32f);
        if (JeepState* c = jeep_load("assets/jeep", "jeep.json", &sand)) {
            if (!jeep_all_.empty() && jeep_all_[0]->dir == c->dir) c->tune = jeep_all_[0]->tune;
            jeep_all_.push_back(c);
        }
    }
    // THE RECOVERY TRUCK (2026-12-05; tools/truck/make_truck.py with TRUCK_TOW=1 -> assets/towtruck; npc/works.h): the
    // truck's cab and chassis with a tilting flatbed (drawn by works_world.cpp works_place), a winch behind the cab.
    // Loaded and tuned with the others, then taken out of the players' cars as the bus is (below): only the NPC
    // pool's copies and a taken one are drawn. Drives as the truck, heavier.
    const std::function<void(PhysicsWorld::VehicleDesc&)> tow_tune = [&](PhysicsWorld::VehicleDesc& t) {
        truck(t);
        t.mass = 6200.0f; t.front_drive = 0.0f;
        t.gears = { 6.80f, 4.20f, 2.70f, 1.80f, 1.30f, 1.00f };
        t.engine_torque = 1300.0f; t.engine_max_rpm = 3000.0f; t.engine_idle_rpm = 650.0f; t.final_drive = 5.2f;
        t.torque_peak = 0.45f; t.shift_time = 0.7f;
    };
    add("assets/towtruck", { 0.86f, 0.62f, 0.05f }, tow_tune, -1.0f, -6);
    // THE POLICE CAR (2026-12-10; tools/police/make_police.py -> assets/police): the saloon in a patrol car's livery - white,
    // a yellow-and-navy check band, POLICE on the flanks, bonnet and boot (the officers' uniform: people.glsl). Taken out of
    // the players' cars as the recovery truck (below): every police car of the NPC world is drawn with it (npc_cars_place).
    add("assets/police", { 0.86f, 0.86f, 0.84f }, saloon, -1.0f, -6);
    add(npc::kMilitaryDir, {.105f,.138f,.105f}, suv, -1.f, -14);
    add(npc::kArmourDir, {.145f,.165f,.103f}, [&](PhysicsWorld::VehicleDesc& t) {
        van(t);
        t.mass=3950.f; t.engine_torque=715.f; t.front_drive=.45f;
        t.com_height=.91f;
    }, -1.f, -14);
    // EVERY VEHICLE WITH WHEELS IS DRIVABLE (2026-12-05, the owner: "drive all cars"; docs/ARCHITECTURE.md). THE ROAD
    // ROLLER (tools/works/make_roller_car.pl -> assets/roller): a tandem roller of ten tonnes, both drums driven, a
    // hydrostatic drive of two speeds (12 and 17 km/h), steered by its articulation (drawn: engine/machine_drive.h).
    // Each drum is two of the physics' wheels; no springs, a low, heavy body that will not roll. Its model is taken out of
    // the players' cars as the recovery truck's (below): a works team's roller in its bay is taken (npc/works.h can_take).
    add("assets/roller", { 0.86f, 0.62f, 0.05f }, [](PhysicsWorld::VehicleDesc& t) {
        t.mass = 10000.0f; t.com_height = 0.75f; t.front_weight = 0.52f;
        t.front_drive = 0.50f;
        t.gears = { 2.00f, 1.40f };
        t.engine_torque = 380.0f; t.engine_max_rpm = 2600.0f; t.final_drive = 24.5f;
        t.engine_idle_rpm = 850.0f; t.engine_inertia = 1.0f; t.torque_peak = 0.40f;
        t.shift_up_full = 0.92f; t.shift_up_easy = 0.70f; t.shift_down_easy = 0.30f; t.shift_down_full = 0.45f;
        t.shift_time = 0.80f; t.engine_loudness = 0.90f;
        t.suspension_rest = 0.06f; t.suspension_travel_up = 0.03f; t.suspension_travel_down = 0.03f;
        t.suspension_hz = 3.2f; t.suspension_damping = 0.75f; t.antiroll = 40000.0f;
        t.max_steer = 0.55f; t.brake_torque = 24000.0f; t.handbrake_torque = 30000.0f;
        t.wheel_mass = 400.0f; t.grip = 0.75f; t.drag = 1.6f; t.downforce = 0.0f;
    }, -1.0f, -15);
    // THE AIRFIELD'S VEHICLES (tools/airfield/make_vehicles.py -> assets/crashtender, refueller, tug; they were baked
    // into the airfield's mesh): players' cars from the start, standing where they stood (assets/airfield/vehicles.spots,
    // jeep_tick "THE AIRFIELD'S VEHICLES"), with the airfield's two cargo trucks (assets/truck, in olive; airfield.cpp
    // no longer bakes them). After every other car: the ones before keep their numbers (A CAR'S KEY).
    if (!std::getenv("VIBE_NO_AIRFIELD_CARS")) {      // VIBE_NO_AIRFIELD_CARS=1: none of them (the airfield shows no vehicles then)
        auto tug = [](PhysicsWorld::VehicleDesc& t) {      // (an aircraft tug: 8 t of ballast for its grip, all-wheel drive, three slow gears, 26 km/h)
            t.mass = 8000.0f; t.com_height = 0.55f; t.front_weight = 0.50f; t.front_drive = 0.50f;
            t.gears = { 5.00f, 2.60f, 1.40f };
            t.engine_torque = 620.0f; t.engine_max_rpm = 3000.0f; t.final_drive = 14.0f;
            t.engine_idle_rpm = 750.0f; t.engine_inertia = 0.8f; t.torque_peak = 0.35f;
            t.shift_up_full = 0.90f; t.shift_up_easy = 0.55f; t.shift_down_easy = 0.28f; t.shift_down_full = 0.42f;
            t.shift_time = 0.6f; t.engine_loudness = 0.85f;
            t.suspension_rest = 0.12f; t.suspension_travel_up = 0.05f; t.suspension_travel_down = 0.05f;
            t.suspension_hz = 2.4f; t.suspension_damping = 0.65f; t.antiroll = 30000.0f;
            t.max_steer = 0.62f; t.brake_torque = 14000.0f; t.handbrake_torque = 18000.0f;
            t.wheel_mass = 60.0f; t.grip = 1.0f; t.drag = 1.2f;
        };
        auto refueller = [&](PhysicsWorld::VehicleDesc& t) {      // (a 6x4 tanker, 16 t loaded: the tipper's diesel and box, softer, slower to stop)
            truck(t);
            t.mass = 16000.0f; t.front_drive = 0.0f; t.com_height = 1.15f; t.front_weight = 0.40f;
            t.gears = { 7.20f, 4.40f, 2.80f, 1.85f, 1.30f, 1.00f };
            t.engine_torque = 2100.0f; t.engine_max_rpm = 2600.0f; t.engine_idle_rpm = 600.0f; t.final_drive = 5.6f;
            t.torque_peak = 0.45f; t.shift_time = 0.8f; t.engine_inertia = 1.3f;
            t.max_steer = 0.50f; t.brake_torque = 18000.0f; t.handbrake_torque = 22000.0f;
            t.wheel_mass = 100.0f; t.drag = 2.0f;
        };
        auto tender = [&](PhysicsWorld::VehicleDesc& t) {      // (a 6x6 crash tender, 18 t with its water: a big V8 diesel, quick for its size)
            truck(t);
            t.mass = 18000.0f; t.front_drive = 0.35f; t.com_height = 1.25f; t.front_weight = 0.42f;
            t.gears = { 5.00f, 3.20f, 2.10f, 1.50f, 1.15f, 1.00f };
            t.engine_torque = 3400.0f; t.engine_max_rpm = 2800.0f; t.engine_idle_rpm = 650.0f; t.final_drive = 5.0f;
            t.torque_peak = 0.45f; t.shift_time = 0.55f; t.engine_inertia = 1.2f;
            t.max_steer = 0.50f; t.brake_torque = 22000.0f; t.handbrake_torque = 26000.0f;
            t.wheel_mass = 120.0f; t.drag = 2.2f;
        };
        struct Spot { std::string kind; float x, y, hd; };
        std::vector<Spot> spots;
        if (std::ifstream f("assets/airfield/vehicles.spots"); f) {
            std::string line;
            while (std::getline(f, line)) {
                std::istringstream ss(line); std::string w; Spot s;
                if ((ss >> w) && w == "car" && (ss >> s.kind >> s.x >> s.y >> s.hd)) spots.push_back(s);
            }
        }
        const glm::vec3 base = places::home().origin("airfield");
        for (const Spot& s : spots) {
            const size_t before = jeep_all_.size();
            if (s.kind == "tug") add("assets/tug", { 0.80f, 0.60f, 0.05f }, tug, -1.0f, -15);
            else if (s.kind == "refueller") add("assets/refueller", { 0.17f, 0.19f, 0.10f }, refueller, -1.0f, -15);
            else if (s.kind == "crashtender") add("assets/crashtender", { 0.62f, 0.035f, 0.025f }, tender, -1.0f, -6);
            else if (s.kind == "truck") add("assets/truck", { 0.17f, 0.19f, 0.10f }, truck, -1.0f, -15);
            if (jeep_all_.size() > before)      // (game x = origin x + x, z = origin z - y; the heading from +y toward +x is the car's -yaw)
                g_spot_cars.push_back({ jeep_all_.back(), glm::vec3(base.x + s.x, base.z - s.y, -s.hd) });
        }
    }
    // THE SPOTTERS' CARS (2026-12-07, the owner: "a parking spot ... park a few NPC cars"): three players' cars in the bays
    // of the spotters' viewpoint at the hill track's end (engine/spotting.h kBays; the place is a package) - enterable,
    // driven, solid and sent over the network as every players' car is; their models are shared with the other cars of
    // their kind (car_part_key). After every other car: the ones before keep their numbers. VIBE_NO_SPOTTING=1: none.
    if (!std::getenv("VIBE_NO_SPOTTING") && !std::getenv("VIBE_NO_HILL_TRACK")) {
        const glm::vec3 at = places::home().origin(spotting::kId, spotting::kAt);
        auto park = [&](int bay, const char* dir, car_colour::Factory paint, auto tune) {
            const size_t before = jeep_all_.size();
            add(dir,paint,tune,-1.f,-13);
            if (jeep_all_.size() > before)
                g_spot_cars.push_back({jeep_all_.back(), {at.x+spotting::kBays[bay].x,at.z+spotting::kBays[bay].y,-spotting::kBayYaw}});
        };
        park(0,"assets/quill",{{.042f,.35f,.29f},car_colour::spruce},[&](auto& t) {
            estate(t);
            t.mass=1695.f; t.engine_torque=535.f; t.front_drive=.32f; t.final_drive=3.55f;
            t.shift_time=.18f; t.grip=1.17f; t.brake_torque=3850.f; t.downforce=.55f;
        });
        park(1,"assets/faro",{{.024f,.168f,.63f},car_colour::cobalt},[&](auto& t) {
            hatchback(t);
            t.mass=1180.f; t.engine_torque=365.f; t.front_drive=.48f; t.final_drive=4.38f;
            t.shift_time=.16f; t.grip=1.16f; t.drag=.42f; t.max_steer=.62f;
        });
        park(3,"assets/mesa",{{.83f,.38f,.07f},car_colour::copper},[&](auto& t) {
            suv(t);
            t.mass=2110.f; t.engine_torque=524.f; t.front_drive=.5f; t.final_drive=4.58f;
            t.wheel_mass=29.f; t.drag=.94f; t.max_steer=.59f;
        });
    }
    // THE TOW YARD'S OWN RECOVERY TRUCK (2026-12-10; the owner: "the yard is completely empty ... a tow truck parked there"):
    // a players' car of the recovery trucks' kind, parked inside the yard's fence (tow_yard.col `towtruck`) - enterable,
    // driven, solid, sent over the network as every players' car is; its deck is drawn by works_world.cpp (works_place).
    // After every other car: the ones before keep their numbers; the FIRST truck of this kind stays the NPC pool's model.
    {
        glm::vec3 pos; float heading = 0.0f;
        if (tow_yard_truck_spot(pos, heading)) {
            const size_t before = jeep_all_.size();
            add("assets/towtruck", { 0.86f, 0.62f, 0.05f }, tow_tune, -1.0f, -6);
            if (jeep_all_.size() > before) {
                g_yard_truck = jeep_all_.back();
                g_spot_cars.push_back({ jeep_all_.back(), glm::vec3(pos.x, pos.z, -heading) });      // (a car's yaw turns the other way)
            }
        }
    }
    std::unordered_map<const JeepState*,float> equipment_load;
    // The west face of row zero is outside the commuter aisles. Leave a bay
    // between vans for door clearance. Append to keep existing player car IDs.
    if (places::home().find("tower")) {
        const glm::vec3 at = places::home().origin("tower");
        auto fleet = [&](const char* path, glm::vec3 paint, float load, float north, bool panel) {
            const size_t before = jeep_all_.size();
            add(path, paint, [&](PhysicsWorld::VehicleDesc& t) {
                if (panel) van(t); else pickup(t);
                t.mass += load;
                t.com_height += load * 0.00016f;
                t.front_weight -= load * 0.00009f;
            }, -1.0f, -15);
            if (jeep_all_.size() > before) {
                equipment_load.emplace(jeep_all_.back(),load);
                g_spot_cars.push_back({jeep_all_.back(), {at.x + 10.1f, at.z - north, -1.5707963f}});
            }
        };
        fleet("assets/fleet/rescue/pickup", {0.72f,0.038f,0.02f}, 490, 17.25f, false);
        fleet("assets/fleet/camper/pickup", {0.51f,0.40f,0.26f}, 330, 22.25f, false);
        fleet("assets/fleet/lighttower/pickup", {0.91f,0.44f,0.03f}, 385, 27.25f, false);
        fleet("assets/fleet/utility/van", {0.03f,0.29f,0.43f}, 160, 32.25f, true);
        fleet("assets/fleet/broadcast/van", {0.78f,0.80f,0.84f}, 280, 37.25f, true);
    }
    // Keep the apron pair and original bays in save order. Append the
    // additional single-seaters after the works cars.
    if (places::home().find("northbank")) {
        const auto at=places::home().origin("northbank");
        auto racer = [&](int bay) {
            const auto& entry=northbank::entries[bay];
            const size_t before=jeep_all_.size();
            add(entry.model(),entry.paint,[&](auto& t){ northbank::race_tune(t,entry.formula); },
                1.f,northbank::body_finish(bay),car_access::Mode::Open,bay);
            if (jeep_all_.size()==before) return;
            const auto p=northbank::garage(bay);
            g_spot_cars.push_back({jeep_all_.back(),{at.x+p.x,at.z+p.y,-northbank::garage_yaw(bay)}});
        };
        racer(northbank::apron_bay);
        const auto count=jeep_all_.size();
        add("assets/luma",{{.85f,.055f,.028f},car_colour::vermilion},[&](auto& t) {
            roadster(t);
            t.mass=1025.f; t.engine_torque=322.f; t.gears={3.23f,2.13f,1.53f,1.18f,.96f,.78f};
            t.final_drive=3.85f; t.shift_time=.2f; t.grip=1.16f; t.drag=.51f; t.brake_torque=2950.f;
        },-1.f,-6);
        if (jeep_all_.size()>count)
            g_spot_cars.push_back({jeep_all_.back(),{at.x-27.f,at.z+24.f,-1.5707963f}});
        for (int bay=0;bay<northbank::bay_count;++bay)
            if (bay!=northbank::apron_bay) racer(bay);
    }
    // Keep the lookout pair in their original save slots. Only the summit
    // cars extend the fleet, after all numbered race and service vehicles.
    if (places::home().find("bruna_lookout")) {
        const auto origin = places::home().origin("bruna_lookout");
        const glm::vec3 offset{origin.x, origin.z, 0.f};
        auto park = [](JeepState* car, glm::vec3 spot) {
            if (car) g_spot_cars.emplace_back(car, spot);
        };
        park(lookout_saloon, offset + volcano::parking::saloon);
        park(lookout_muscle, offset + volcano::parking::muscle);
        const auto& road = volcano::route();
        if (road.size() >= 3) {
            const auto bays = volcano::parking::summit(road[road.size() - 3], road.back());
            park(add("assets/suv", {{.035f,.16f,.39f},car_colour::fjord}, suv, -1.f, -13), bays[0]);
            park(add("assets/roadster", {{.82f,.095f,.025f},car_colour::garnet}, roadster, -1.f, -13), bays[1]);
            park(add("assets/pickup", {{.58f,.47f,.29f},car_colour::dune}, pickup, -1.f, -15), bays[2]);
        }
    }
    // Append the two tower cars after the summit bays so the other starting
    // slots keep their save and network IDs. They have no traffic kind.
    if (tower_vans) {
        const auto tower = places::home().origin("tower");
        for (const auto& model : coastal_vans::cars) {
            const auto body=model.trail ? car_colour::copper : car_colour::petrol;
            auto* car = add(model.dir, {model.paint,body}, [&](auto& t){ coastal_vans::tune(t, model.trail); },
                            -1.f, car_paint::metallic);
            if (car) g_spot_cars.emplace_back(car, coastal_vans::parking(tower,model));
        }
    }
    log::infof("[boot] vehicles: %zu prefetches, waited %.1f ms",g_car_reads.size(),g_car_read_wait*1000.);
    g_car_reads.clear();
    g_mesh_file_cache_on = false; g_mesh_file_cache.clear(); g_body_cut_cache.clear(); g_door_cache.clear();
    if (jeep_all_.empty()) return;
    // HANDLING, 2026-11-27 ("feels a bit sluggish, as if gravity is too low"). Every kind: it
    // falls at 1.45 g (lands sooner off a crest, floats less), springs a little stiffer and
    // better damped (the body settles in one swing), the tyres a little more grip, the engine
    // spins up faster. Steering is quicker in jeep_tick (kSteerRate). Measured with
    // VIBE_TEST_JEEP_PERF (docs/ARCHITECTURE.md "Handling, 2026-11-27"). VIBE_CAR_TUNE=old: as before.
    g_car_tune_old = std::getenv("VIBE_CAR_TUNE") && std::string(std::getenv("VIBE_CAR_TUNE")) == "old";
    if (!g_car_tune_old)
        for (JeepState* c : jeep_all_) {
            PhysicsWorld::VehicleDesc& t = c->tune;
            t.gravity = 14.2f;
            t.suspension_hz *= 1.12f;
            t.suspension_damping = std::min(t.suspension_damping + 0.06f, 0.75f);
            t.grip *= 1.06f;
            t.engine_inertia *= 0.80f;
        }
    // OFF-ROAD, 2026-11-27 (plan A of the study of the reference off-road game; docs/ARCHITECTURE.md
    // "Cars: off-road springs, grip by the ground"). Every kind: progressive bump stops, tyres that
    // grip a little less per newton the harder they are pressed (weight thrown onto one wheel is
    // worth less than it costs the other), the ground's grip and drag under each wheel (jeep_tick,
    // "THE GROUND UNDER EACH WHEEL"), a little air control. The off-road kinds (jeep, pickup, SUV,
    // truck) besides: long travel on soft springs preloaded so they sit near their droop, damping
    // 0.42, anti-roll bars at 0.45, heavier wheels, tyres that hold their grip past the peak, full
    // air control. The road cars keep their springs, so they keep their snappy handling on the road;
    // they get a quarter more bump travel. VIBE_CAR_OFFROAD=0 (or VIBE_CAR_TUNE=old): none of it.
    {
        const char* ov = std::getenv("VIBE_CAR_OFFROAD");
        const bool offroad = !g_car_tune_old && !(ov && ov[0] == '0');
        for (JeepState* c : (offroad ? jeep_all_ : std::vector<JeepState*>{})) {
            PhysicsWorld::VehicleDesc& t = c->tune;
            const float R = c->wheel_radius;
            const std::string leaf = c->dir.substr(c->dir.find_last_of("/\\") + 1);
            const bool off = leaf == "jeep" || leaf == "pickup" || leaf == "suv" || leaf == "mesa" || leaf == "truck" || leaf == "storm";
            t.bump_stop = 1.0f; t.load_sensitivity = 0.10f; t.air_control = 0.3f;
            if (off) {
                t.long_travel = true;
                t.suspension_hz *= 0.75f; t.suspension_damping = 0.42f;
                t.suspension_travel_up = std::max(t.suspension_travel_up, 0.62f * R);
                t.suspension_travel_down = 0.22f * R;
                t.suspension_rest = std::max(t.suspension_rest, t.suspension_travel_up + 0.06f);     // (the wheel's mount moves up with it: the car stands as high)
                t.antiroll *= 0.45f; t.wheel_mass *= 1.3f; t.flat_slide = 1.0f; t.air_control = 1.0f;
            } else {
                t.suspension_travel_up *= 1.25f;
                t.suspension_rest = std::max(t.suspension_rest, t.suspension_travel_up + 0.04f);
            }
        }
    }
    // THE CARS DRIVEN BY THEIR CAGE (2026-11-27, plan F; engine/cage_car.h; the numbers per kind:
    // npc/car_handling.h; docs/ARCHITECTURE.md "Cars driven by the cage"). The kind's damage cage
    // (32 points, 160 beams) carries the car's mass; Jolt's rigid vehicle is the fallback.
    // VIBE_CAR_CAGE unset or 1: the kinds whose row says `on`; all: every kind; 0: none (the rigid
    // vehicle for all); a list of folders ("jeep,sportscar"): those.
    {
        const char* cv = std::getenv("VIBE_CAR_CAGE");
        const std::string want = cv ? cv : "";
        const bool none = want == "0" || g_car_tune_old;
        for (JeepState* c : (none || !cdmg_ ? std::vector<JeepState*>{} : jeep_all_)) {
            const std::string leaf = c->dir.substr(c->dir.find_last_of("/\\") + 1);
            const npc::CarHandling* hd = npc::car_handling(leaf.c_str());
            if (!hd) continue;
            const bool listed = !want.empty() && want != "1" && want != "all";
            const bool on = want == "all" ? true : listed ? ("," + want + ",").find("," + leaf + ",") != std::string::npos : hd->on;
            if (!on) continue;
            const car_damage::Cage* cg = cdmg_->cage_of(c->dir);
            if (!cg || cg->rest.size() < 8) continue;
            PhysicsWorld::VehicleDesc& t = c->tune;
            t.structure=car_structure::layout(leaf);
            t.rear_engine=t.structure.aft;
            t.cage = true;
            t.cage_nodes = cg->rest;
            t.cage_beams.clear();
            for (const auto& b : cg->beams) t.cage_beams.push_back({ b.a, b.b });
            t.chassis_k = hd->chassis_k; t.chassis_damp = hd->chassis_damp;
            t.suspension_hz = hd->spring_hz; t.suspension_damping = hd->damping;
            t.suspension_travel_up = hd->travel_up * c->wheel_radius; t.suspension_travel_down = hd->travel_down * c->wheel_radius;
            t.long_travel = hd->long_travel;
            t.suspension_rest = std::max(t.suspension_rest, t.suspension_travel_up + 0.06f);
            t.antiroll = hd->antiroll; t.com_height = hd->com_height; t.front_weight = hd->front_weight;
            // The base cage tune replaces the fallback balance above.
            // Reapply just the equipment shift, leaving the mass intact.
            if (auto it=equipment_load.find(c);it!=equipment_load.end()) {
                t.com_height+=it->second*.00016f;
                t.front_weight-=it->second*.00009f;
            }
            t.slide_drop = hd->slide_drop; t.damping_speed = hd->damping_speed;
            t.tyre_node_speed = hd->tyre_node_speed; t.locked_diff = hd->locked_diff;
            t.stability = tyre::kind_stability(leaf.c_str());      // (the stability helper, with the brush tyre: engine/tyre_brush.h)
            c->flex_show = hd->flex_show;
            log::infof("[car] %s is driven by its cage: %zu points, %zu beams, chassis %.0e N/m, springs %.2f Hz, travel %.2f / %.2f m%s",
                       c->dir.c_str(), t.cage_nodes.size(), t.cage_beams.size(), double(t.chassis_k), double(t.suspension_hz),
                       double(t.suspension_travel_up), double(t.suspension_travel_down), t.long_travel ? " (preloaded)" : "");
        }
    }
    // (every cage is made: the parts' vertices wait packed for a car of the kind to be hit - state/car_damage.h)
    const auto kept = pack_vehicle_parts();
    if (cdmg_) for (auto& kv : cdmg_->models) if (kv.second) kv.second->pack_spare(kept);
    // (the bus: out of the players' cars, parked far under the world - only its copies are drawn)
    for (size_t i = 0; i < jeep_all_.size(); ++i)
        if (dir_kind(jeep_all_[i]->dir) == npc::kBus) {
            bus_model_ = jeep_all_[i];
            jeep_all_.erase(jeep_all_.begin() + ptrdiff_t(i));
            jeep_park(*bus_model_, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
            bus_model_->posed = false;
            break;
        }
    // (the recovery truck, the same way: only the model the NPC pool and a taken one copy)
    for (size_t i = 0; i < jeep_all_.size(); ++i)
        if (dir_kind(jeep_all_[i]->dir) == npc::kTow) {
            g_tow_model = jeep_all_[i];
            jeep_all_.erase(jeep_all_.begin() + ptrdiff_t(i));
            jeep_park(*TOW_MODEL, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
            TOW_MODEL->posed = false;
            break;
        }
    for (auto it=jeep_all_.begin(); it!=jeep_all_.end();) {
        const int k=dir_kind((*it)->dir);
        if (k!=npc::kMilitaryModel && k!=npc::kArmourModel) { ++it; continue; }
        g_reserve[k-npc::kMilitaryModel]=*it;
        jeep_park(**it,glm::vec3(0,-20000,0),0.f);
        (*it)->posed=false;
        it=jeep_all_.erase(it);
    }
    // (2026-12-10: the police car, the same way: the pool lends its model to the player on entry)
    for (size_t i = 0; i < jeep_all_.size(); ++i)
        if (dir_kind(jeep_all_[i]->dir) == npc::kPoliceCar) {
            g_police_model = jeep_all_[i];
            jeep_all_.erase(jeep_all_.begin() + ptrdiff_t(i));
            jeep_park(*POLICE_MODEL, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
            POLICE_MODEL->posed = false;
            break;
        }
    // (2026-12-05: the road roller, the same way: only the model a taken one copies - works_world.cpp draws the teams')
    for (size_t i = 0; i < jeep_all_.size(); ++i)
        if (dir_kind(jeep_all_[i]->dir) == npc::kRoller) {
            g_roller_model = jeep_all_[i];
            jeep_all_.erase(jeep_all_.begin() + ptrdiff_t(i));
            jeep_park(*ROLLER_MODEL, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
            ROLLER_MODEL->posed = false;
            break;
        }
    // A CAR'S KEY (net_state.h car_key_*): the same car has the same key on every machine, whatever its number in
    // this list; two alike (folder, file, paint) are told apart by how many came before. The list's keys in the log:
    // two machines whose lines differ number their cars differently (another build or set of assets).
    {
        std::string keys;
        std::vector<uint16_t> base;
        for (const JeepState* c : jeep_all_) base.push_back(c->net_key);
        for (size_t i = 0; i < jeep_all_.size(); ++i) {
            const int nth = int(std::count(base.begin(), base.begin() + ptrdiff_t(i), base[i]));
            jeep_all_[i]->net_key = net::car_key_nth(base[i], nth);
            car_plate::assign(jeep_draw_, *jeep_all_[i], jeep_all_[i]->net_key, false);
            char b[8]; std::snprintf(b, sizeof(b), " %04X", unsigned(jeep_all_[i]->net_key)); keys += b;
        }
        log::infof("[jeep] the players' cars' keys (%zu):%s", jeep_all_.size(), keys.c_str());
    }
    const int pick = std::getenv("VIBE_TEST_CAR") ? std::atoi(std::getenv("VIBE_TEST_CAR")) : 0;      // (tests: which one is simulated first)
    jeep_ = jeep_all_[size_t(std::clamp(pick, 0, int(jeep_all_.size()) - 1))];
    npc_cars_init();
    log::infof("[boot] fleet staging: %zu shared parts wait for a car that shows them", vehicle_uploads_.size());
}

VulkanEngine::JeepState* VulkanEngine::jeep_load(const std::string& dir, const std::string& json, const glm::vec3* paint, const std::function<void(JeepState&)>& configure) {
    if (animlab_active() && !(dir == "assets/jeep" && json == "jeep.json" && !paint)) return nullptr;      // (the animation lab: only the player's own jeep - 4 s of the start - player/animlab.h)
    auto jtm_ = [t_prev = std::chrono::steady_clock::now()](int line) mutable {
        static const bool li = std::getenv("VIBE_LOG_INIT") != nullptr;
        const auto now = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(now - t_prev).count();
        t_prev = now;
        if (li && ms > 8.0) log::infof("[jeep-step] up to line %d: %.0f ms", line, ms);
    };
#define JTM() jtm_(__LINE__)
    JeepState* jp = new JeepState();
    JeepState& J = *jp;
    // A fitted vehicle keeps a distinct network and damage identity. Share
    // the chassis, its cut cache, wheels and entry points with the base model.
    const bool fitted = dir.rfind("assets/fleet/", 0) == 0;
    const auto slash = dir.rfind('/');
    const std::string base = fitted ? "assets/" + dir.substr(slash + 1) : dir;
    J.dir = dir;
    {   // (its key on the network: folder, file and paint - made unique in init_jeep, A CAR'S KEY)
        const float pc[3] = { paint ? paint->x : 0.0f, paint ? paint->y : 0.0f, paint ? paint->z : 0.0f };
        J.net_key = net::car_key_startup(dir.c_str(), json.c_str(), pc, 0);
    }
    J.draw_first = jeep_draw_.size();
    std::ifstream jf(base + "/" + json);
    if (!jf) { log::warnf("[jeep] %s/%s missing - no such car", dir.c_str(), json.c_str()); delete jp; return nullptr; }
    std::stringstream ss; ss << jf.rdbuf();
    const std::string js = ss.str();
    {
        const size_t w = js.find("\"wheels\"");
        const char* names[4] = { "front_left", "front_right", "rear_left", "rear_right" };
        const glm::vec3 def[4] = { { -0.75f, 0.4f, -1.2f }, { 0.75f, 0.4f, -1.2f }, { -0.75f, 0.4f, 1.2f }, { 0.75f, 0.4f, 1.2f } };
        for (int i = 0; i < 4; ++i) J.wheel_pos[i] = v3(json_nums(js, names[i], w == std::string::npos ? 0 : w), 0, def[i]);
        if (auto v = json_nums(js, "wheel_radius"); !v.empty()) J.wheel_radius = v[0];
        if (auto v = json_nums(js, "wheel_width"); !v.empty()) J.wheel_width = v[0];
        // (rear wheels of their own size: the springs and tyres work with the front's radius, the rear axle is
        //  put that much lower so the car stands level, and the wheels are drawn that much higher - jeep_place)
        if (auto v = json_nums(js, "wheel_radius_rear"); !v.empty() && v[0] > J.wheel_radius) {
            J.rear_lift = v[0] - J.wheel_radius;
            J.wheel_pos[2].y -= J.rear_lift; J.wheel_pos[3].y -= J.rear_lift;
        }
        J.seat = v3(json_nums(js, "seat_driver"), 0, J.seat);
        if (auto v = json_nums(js, "eye_up"); !v.empty()) J.eye_up = glm::clamp(v[0], 0.4f, 1.0f);      // (state/jeep.h seat_eye)
        J.exit_left = v3(json_nums(js, "exit_left"), 0, J.exit_left);
        J.exit_right = v3(json_nums(js, "exit_right"), 0, J.exit_right);
        J.steering_hub = v3(json_nums(js, "steering_hub"), 0, J.steering_hub);
        { const auto v = json_nums(js, "headlights"); J.head[0] = v3(v, 0, J.head[0]); J.head[1] = v3(v, 3, J.head[1]); }
        { const auto v = json_nums(js, "tail_lights"); J.tail[0] = v3(v, 0, J.tail[0]); J.tail[1] = v3(v, 3, J.tail[1]); }
        if (auto v = json_nums(js, "steering_tilt_deg"); !v.empty()) J.steering_tilt = v[0];
        size_t at = js.find("\"collision_boxes\"");
        while (at != std::string::npos) {
            size_t e1 = 0, e2 = 0;
            const auto c = json_nums(js, "center", at, &e1);
            if (c.size() < 3) break;
            const auto h = json_nums(js, "half_extents", e1, &e2);
            if (h.size() < 3) break;
            J.boxes.push_back({ glm::vec3(c[0], c[1], c[2]), glm::vec3(h[0], h[1], h[2]) });
            at = e2;
        }
    } JTM();
    if (J.boxes.empty()) J.boxes.push_back({ glm::vec3(0.0f, 0.75f, 0.0f), glm::vec3(0.8f, 0.35f, 1.8f) });

    // THE BODY IN PIECES (2026-11-27; car_damage.h "pieces", docs/ARCHITECTURE.md "Cars: damage"). The
    // models are one skin with the panel gaps drawn on it, so the parts that open or come off are cut
    // out of body.mesh here, by a rule on each triangle's middle from the car's own numbers
    // (car_damage::piece_of): the two front doors (as before), the bumpers, the bonnet, the mirrors.
    // Shut / attached, each is the same triangles in the same place: nothing shows. body.mesh is
    // read once. `part`: -1 everything, else only the triangles of that piece (0 = the body).
    const bool is_bus = dir_kind(dir) == npc::kBus;      // (the shuttle: no hinged doors, no bonnet or wings - its damage is the cage's dents)
    // (2026-12-05, the machines: car.json "doors": 0 - open-sided, a cab whose doors the rule would not find; "pieces": 0 - no
    //  bumper, bonnet or wings to cut out of a roller's or a tug's body)
    const auto json_off = [&](const char* key) { const auto v = json_nums(js, key); return !v.empty() && v[0] == 0.0f; };
    const bool has_doors = dir.find("jeep") == std::string::npos && !is_bus && !std::getenv("VIBE_NO_CAR_DOORS") && !json_off("doors");      // (the jeep is open-sided)
    const bool has_pieces = !is_bus && !std::getenv("VIBE_NO_CAR_PIECES") && !json_off("pieces");
    std::vector<game::MeshGroup> body_groups = car_mesh_groups(base + "/body.mesh");
    car_lamps_scan(J, body_groups);      // (the lamps: indicators split by side, the lit clusters found - car_lamps.cpp)
    car_damage::Shape shape;
    {
        glm::vec3 lo(1e9f), hi(-1e9f);
        std::vector<glm::vec3> pts;
        for (const auto& g : body_groups) for (const auto& v : g.mesh.verts) { lo = glm::min(lo, v.p); hi = glm::max(hi, v.p); pts.push_back(v.p); }
        shape.lo = lo; shape.hi = hi;
        shape.hull_x = 0.0f;
        for (const auto& b : J.boxes) shape.hull_x = std::max(shape.hull_x, std::abs(b.center.x) + b.half_extents.x);
        if (shape.hull_x <= 0.0f) shape.hull_x = std::max(std::abs(lo.x), std::abs(hi.x));
        for (int w = 0; w < 4; ++w) shape.wheel[w] = J.wheel_pos[w];
        shape.wheel_r = J.wheel_radius; shape.seat = J.seat; shape.steering_hub = J.steering_hub; shape.doors = has_doors;
        // A deeply raked screen can start much farther forward than the steering column.
        if (auto z=json_nums(js,"bonnet_rear_z"); !z.empty()) shape.bonnet_rear_z=z[0];
        shape.bonnet_y = pts.empty() ? -1.0f : car_damage::bonnet_top(shape, pts.data(), pts.size());
        {   // (the boot: a lid on a deck - saloon, sports car, roadster -, a tailgate - the others -, none on the jeep)
            const std::string leaf = dir.substr(dir.find_last_of("/\\") + 1);
            shape.boot = leaf == "jeep" ? 0 : (leaf == "saloon" || leaf == "police" || leaf == "sportscar" || leaf == "roadster" || leaf == "muscle" || leaf == "banger") ? 1 : 2;
            shape.boot_y = pts.empty() ? -1.0f : car_damage::boot_top(shape, pts.data(), pts.size());
            if (leaf=="apex8" || leaf=="comet27") shape.boot=0; // Fixed wing on uprights.
            if (auto y=json_nums(js,"deck_lid_y"); !y.empty() && y[0]>0.f) {
                shape.boot = 1;
                shape.boot_y = y[0]; // exclude the wing or roll hoops from the measurement
            }
            else if (shape.boot == 1 && !(shape.boot_y > 0.0f && shape.boot_y < shape.seat.y - 0.15f)) shape.boot = 2;      // (no low deck: its back is a tailgate)
        }
    } JTM();
    // The GT has two side ducts and no centre grille. Use that attachment
    // slot for the separate 18 mm carbon blade below its front valance.
    const bool splitter=dir.ends_with("/sportscar");
    const bool open_wing=dir.ends_with("/apex8"), gt_wing=dir.ends_with("/comet27");
    auto piece_of = [&](const glm::vec3& c) -> int {
        if (has_pieces && (open_wing || gt_wing)) {
            // Separate the exported blade and rear plane from the nose
            // and deck. Reuse the two independently replicated releases.
            if (open_wing && c.z<-1.92f && c.y<.34f) return car_damage::kGrille;
            if (gt_wing && c.z<-1.79f && c.y<.157f) return car_damage::kGrille;
            if (open_wing ? (c.z>1.91f && c.y>.55f):(c.z>1.77f && c.y>1.02f))
                return car_damage::kBoot;
        }
        if (splitter && has_pieces && c.y>=.149f && c.y<=.169f &&
            c.z<shape.wheel[0].z-shape.wheel_r && std::abs(c.x)<=.821f) return car_damage::kGrille;
        const int p = car_damage::piece_of(shape, c);
        if ((splitter || open_wing || gt_wing) && p==car_damage::kGrille) return car_damage::kFixed;
        if ((open_wing || gt_wing) && p==car_damage::kBoot) return car_damage::kFixed;
        if ((p == car_damage::kDoorL || p == car_damage::kDoorR) && !has_doors) return 0;
        if (p >= car_damage::kBumperF && !has_pieces) return 0;
        return p;
    };
    // (CLEAN SEAMS: the body cut straight along the planes of the pieces' rule first, so every piece -
    //  and the hole it leaves - has a straight edge. VIBE_NO_CLEAN_SEAMS=1: the triangles as they are)
    if ((has_pieces || has_doors) && !std::getenv("VIBE_NO_CLEAN_SEAMS")) {
        struct Pl { int axis; float at; glm::vec3 lo, hi; };
        std::vector<Pl> planes;
        const glm::vec3 BIG(1e9f), m(0.05f);
        const float zf = 0.5f * (shape.wheel[0].z + shape.wheel[1].z), zr = 0.5f * (shape.wheel[2].z + shape.wheel[3].z), R = shape.wheel_r;
        const float yb = 0.5f * (shape.wheel[0].y + shape.wheel[2].y) + 0.55f * R;
        const float zbf = zf - R - 0.12f, zbr = zr + R + 0.12f;
        if (has_pieces) {
            // (each piece's planes only where that piece is: its box a few centimetres wider)
            planes.push_back({ 2, zbf, glm::vec3(-BIG.x, -BIG.y, -BIG.z), glm::vec3(BIG.x, yb, zbf) + m });
            planes.push_back({ 1, yb, glm::vec3(-BIG.x, -BIG.y, -BIG.z), glm::vec3(BIG.x, BIG.y, zbf) + m });
            planes.push_back({ 2, zbr, glm::vec3(-BIG.x, -BIG.y, zbr) - m, glm::vec3(BIG.x, yb, BIG.z) + m });
            planes.push_back({ 1, yb, glm::vec3(-BIG.x, -BIG.y, zbr) - m, BIG });
            if (shape.bonnet_y > 0.0f) {
                if (!splitter && shape.bonnet_y>yb) {
                    const float x=.61f*shape.hull_x,z=std::min(shape.lo.z+.19f,zf-R);
                    const glm::vec3 a=glm::vec3(-x,yb,shape.lo.z)-m,b=glm::vec3(x,shape.bonnet_y,z)+m;
                    planes.push_back({0,-x,a,b}); planes.push_back({0,x,a,b});
                    planes.push_back({1,shape.bonnet_y,a,b}); planes.push_back({2,z,a,b});
                }
                const glm::vec3 blo(-(shape.hull_x - 0.04f), shape.bonnet_y - 0.10f, zbf), bhi(shape.hull_x - 0.04f, BIG.y, shape.bonnet_end());
                planes.push_back({ 2, bhi.z, blo - m, bhi + m }); planes.push_back({ 2, blo.z, blo - m, bhi + m }); planes.push_back({ 1, blo.y, blo - m, bhi + m });
                planes.push_back({ 0, bhi.x, blo - m, bhi + m }); planes.push_back({ 0, blo.x, blo - m, bhi + m });
            }
            // (the boot lid or tailgate: its sides, its bottom over the bumper, its front edge; the front
            //  wings: their inner edge, their top under the bonnet's edge, their back at the door)
            const float bx = shape.hull_x - 0.06f;
            if (shape.boot == 1 && shape.boot_y > 0.0f) {
                const glm::vec3 klo(-bx, yb, zr + 0.15f), khi(bx, shape.boot_y + 0.05f, BIG.z);
                planes.push_back({ 0, -bx, klo - m, khi + m }); planes.push_back({ 0, bx, klo - m, khi + m });
                planes.push_back({ 1, yb, klo - m, khi + m }); planes.push_back({ 2, zr + 0.15f, klo - m, khi + m });
                planes.push_back({ 1, shape.boot_y - 0.10f, glm::vec3(-bx, -BIG.y, zr + 0.15f) - m, glm::vec3(bx, BIG.y, shape.hi.z - 0.18f) + m });
                planes.push_back({ 2, shape.hi.z - 0.18f, glm::vec3(-bx, yb, zr) - m, glm::vec3(bx, shape.boot_y - 0.10f, BIG.z) + m });
            } else if (shape.boot == 2) {
                const float z0 = std::max(shape.hi.z - 0.30f, zr + R);
                const glm::vec3 klo(-bx, yb, z0), khi(bx, BIG.y, BIG.z);
                planes.push_back({ 0, -bx, klo - m, khi + m }); planes.push_back({ 0, bx, klo - m, khi + m });
                planes.push_back({ 1, yb, klo - m, khi + m }); planes.push_back({ 2, z0, klo - m, khi + m });
            }
            {
                const float top = shape.bonnet_y > 0.0f ? shape.bonnet_y - 0.10f : yb + 0.45f, zd = shape.seat.z - 1.05f, xi = shape.hull_x - 0.28f;
                for (float s : { -1.0f, 1.0f }) {
                    const glm::vec3 wlo(s < 0.0f ? -BIG.x : xi, yb, zbf), whi(s < 0.0f ? -xi : BIG.x, top, zd);
                    planes.push_back({ 0, s * xi, wlo - m, whi + m }); planes.push_back({ 1, top, wlo - m, whi + m });
                    planes.push_back({ 2, zd, wlo - m, whi + m });
                }
            }
        }
        if (has_doors) {
            const float sx = std::abs(shape.seat.x);
            for (float s : { -1.0f, 1.0f }) {
                const glm::vec3 dlo(s < 0.0f ? -BIG.x : sx + 0.30f, 0.30f, shape.seat.z - 1.05f), dhi(s < 0.0f ? -(sx + 0.30f) : BIG.x, 2.4f, shape.seat.z + 0.50f);
                planes.push_back({ 1, dlo.y, dlo - m, dhi + m }); planes.push_back({ 2, dlo.z, dlo - m, dhi + m }); planes.push_back({ 2, dhi.z, dlo - m, dhi + m });
                planes.push_back({ 0, s < 0.0f ? dhi.x : dlo.x, dlo - m, dhi + m });
            }
        }
        size_t before = 0, after = 0;
        const std::string cut_key = base + "|" + json;
        const auto cut_it = g_mesh_file_cache_on ? g_body_cut_cache.find(cut_key) : g_body_cut_cache.end();
        if (cut_it != g_body_cut_cache.end()) {
            for (const auto& g : body_groups) before += g.mesh.idx.size() / 3;
            body_groups = cut_it->second;
            for (const auto& g : body_groups) after += g.mesh.idx.size() / 3;
        } else {
            startup::Key hash;
            hash.add(planes);
            for (const auto& g : body_groups) {
                before += g.mesh.idx.size()/3;
                hash.bytes(g.name.data(),g.name.size());
                hash.add(g.mesh.verts); hash.add(g.mesh.idx);
            }
            const auto file = cache_path("startup/car-v1-")+std::to_string(hash.value)+".vmk";
            const game::meshcook::Key source{hash.value,0,1};
            std::vector<game::meshcook::Group> cuts;
            static_assert(sizeof(game::LevelVertex)==8*sizeof(float));
            bool cached = startup::enabled() && game::meshcook::read(file,source,cuts) && cuts.size()==body_groups.size();
            for (size_t i=0; cached && i<cuts.size(); ++i) {
                const auto& c = cuts[i];
                cached = c.name==body_groups[i].name && c.verts.size()%8==0 && c.idx.size()%3==0 &&
                    std::all_of(c.idx.begin(),c.idx.end(),[&](uint32_t j){ return j<c.verts.size()/8; });
            }
            if (cached) ++startup::hits;
            else { ++startup::misses; cuts.clear(); }
            for (auto& g : body_groups) {
                auto& mesh = g.mesh;
                if (cached) {
                    auto& c = cuts[size_t(&g-body_groups.data())];
                    mesh.verts.resize(c.verts.size()/8);
                    if (!mesh.verts.empty()) std::memcpy(mesh.verts.data(),c.verts.data(),c.verts.size()*sizeof(float));
                    mesh.idx = std::move(c.idx);
                } else {
                    for (const auto& pl : planes) split_by_plane(mesh, pl.axis, pl.at, pl.lo, pl.hi);
                    if (startup::enabled()) {
                        auto& c = cuts.emplace_back();
                        c.name = g.name; c.idx = mesh.idx;
                        c.verts.resize(mesh.verts.size()*8);
                        if (!mesh.verts.empty()) std::memcpy(c.verts.data(),mesh.verts.data(),c.verts.size()*sizeof(float));
                    }
                }
                after += mesh.idx.size()/3;
            }
            if (!cached && startup::enabled() && game::meshcook::write(file,source,cuts)) ++startup::writes;
            if (g_mesh_file_cache_on) g_body_cut_cache[cut_key] = body_groups;
        }
        log::infof("[jeep] %s: body cut along %zu planes for the pieces (%zu -> %zu triangles)", dir.c_str(), planes.size(), before, after);
    } JTM();
    // (car damage keeps the body's vertices of each kind, once: car_damage.cpp bends them)
    std::shared_ptr<CarDamageState::Model> dmodel;
    bool dmodel_new = false;
    if (cdmg_) {
        auto& slot = cdmg_->models[dir];
        if (!slot) { slot = std::make_shared<CarDamageState::Model>(); dmodel_new = true; }
        dmodel = slot;
        if (dmodel_new) {
            dmodel->shape = shape;
            dmodel->deck_y=car_underbody::deck(body_groups,.5f*(J.wheel_pos[0].z+J.wheel_pos[2].z),shape.lo.y);
            const std::string leaf = dir.substr(dir.find_last_of("/\\") + 1);
            dmodel->toughness = leaf == "bus" ? 2.5f : (leaf == "truck" || leaf == "tipper") ? 2.0f : leaf == "jeep" ? 1.4f : (leaf == "pickup" || leaf == "suv" || leaf == "van" || leaf == "ambulance") ? 1.2f : 1.0f;
            if (leaf == "banger") dmodel->toughness = 1.6f;      // (2026-12-04: welded cage, plated doors, push bar - engine/banger.h)
            if (dir==npc::kArmourDir) dmodel->toughness=3.6f;
            if (dir==npc::kMilitaryDir) dmodel->toughness=1.5f;
            if (const auto tv = json_nums(js, "toughness"); !tv.empty() && tv[0] > 0.0f) dmodel->toughness = tv[0];      // (2026-12-05: the machines' own, car.json)
        }
    } JTM();
    // Set the bay before uploading materials. Different numbers and team
    // colours share the same body, damage parts and GPU vertex buffers.
    if (configure) configure(J);
    const auto* entry = J.cup_bay>=0 ? &northbank::entries[J.cup_bay] : nullptr;
    const int race_number = [&] {
        if (entry) return entry->number;
        if (open_wing || gt_wing) return open_wing ? 8:27;
        const auto v = json_nums(js, "race_number");
        return v.empty() ? 0 : int(v[0]);
    }();
    // These are templates parked underground until traffic needs a copy.
    // VIBE_FULL_FLEET=1: upload all traffic and hidden damage meshes before play.
    const bool full = std::getenv("VIBE_RELEASE_COOK") || std::getenv("VIBE_FULL_FLEET");
    const int kind = vehicle_stream_kind(dir);
    const bool pool_only = !full;      // (every kind streams since 2026-12-25: VehicleUpload above)
    auto add_groups = [&](std::vector<game::MeshGroup> groups, int copies, int part, bool keep) -> size_t {
        size_t n = 0;
        std::vector<CastleMeshGpu> made;
        std::vector<uint8_t> made_fresh;      // (1: made here, 0: shared with an earlier car of the model)
        std::vector<std::pair<glm::vec3, glm::vec3>> bounds;
        std::vector<uint8_t> kinds;
        std::vector<uint8_t> paints;
        for (auto& g : groups) {
            if (g.mesh.idx.empty()) continue;
            if (g.mesh.tex_normal == car_plate::material) continue; // already finished, preserve the plate UVs
            int sp = 0; char sc = 0;
            const bool digit=banger::segment_of(g.name, sp, sc);
            const bool lit=digit && banger::segment_on(race_number, sp, sc);
            const JMat* m = digit && (open_wing || gt_wing) ? jmat(lit ? "s_ice":"s_ink") : jmat(g.name);
            game::LevelMesh& lm = g.mesh;
            lm.tex_albedo = lm.tex_normal = m->tex;
            lm.tint = m->tint; lm.fallback = m->tex >= 0 ? m->tint * 0.5f : m->tint;
            if (paint && g.name == "s_paint") lm.tint = lm.fallback = *paint;
            if (entry) {
                const bool stripe=g.name==(entry->formula ? "s_lime":"s_ember");
                if (stripe) lm.tint=lm.fallback=entry->stripe;
                if (stripe || digit || g.name=="s_ink") {
                    const auto coat=car_paint::livery(northbank::body_finish(J.cup_bay),false);
                    lm.tex_albedo=coat.albedo;
                    lm.tex_normal=coat.normal;
                }
            }
            if (digit && !open_wing && !gt_wing)
                lm.tint = lm.fallback = lit ? glm::vec3(0.018f, 0.018f, 0.02f) : jmat("s_gauge")->tint;
            lm.emissive = m->emissive; lm.full_emissive = m->full;
            lm.relief = 0.0f;
            lm.bmin = glm::vec3(1e9f); lm.bmax = glm::vec3(-1e9f);
            for (auto& v : lm.verts) { v.u /= m->tile; v.v /= m->tile; lm.bmin = glm::min(lm.bmin, v.p); lm.bmax = glm::max(lm.bmax, v.p); }
        }
        static const bool unshared = std::getenv("VIBE_CARS_UNSHARED") != nullptr;      // VIBE_CARS_UNSHARED=1: every players' car its own meshes, as before 2026-12-07 (a second car of a model shares the first one's)
        static std::unordered_map<std::string, CastleMeshGpu> g_car_part_cache;
        static uint64_t cache_gen = 0;
        if (cache_gen != g_car_part_gen) { g_car_part_cache.clear(); cache_gen = g_car_part_gen; }
        std::vector<std::string> keys(groups.size());
        for (size_t gi = 0; gi < groups.size(); ++gi) if (!unshared && !groups[gi].mesh.idx.empty()) keys[gi] = car_part_key(base, part, groups[gi]);
        const auto known = [&](size_t gi) { return !keys[gi].empty() && g_car_part_cache.count(keys[gi]) > 0; };
        {   // (2026-12-04: the parts' levels of detail read - the first time ever: made - on all cores before the parts
            //  are made one by one: engine/mesh_lod.h "many meshes at once"; a first-ever start made them here in turn, 2.5 s for the cars)
            std::vector<MeshLodAsk> asks;
            for (auto& g : groups)
                if (!pool_only && !g.mesh.idx.empty() && !g.mesh.sway && g.mesh.tex_albedo != -3 && !known(size_t(&g - groups.data())))
                    asks.push_back({ reinterpret_cast<const Vertex*>(g.mesh.verts.data()), g.mesh.verts.size(), g.mesh.idx.data(), g.mesh.idx.size() });
            prepare_mesh_lods_many(asks);
        }
        GpuAsyncBatch uploads(device_, graphics_queue_, graphics_queue_family_);
        for (auto& g : groups) {
            if (g.mesh.idx.empty()) continue;
            game::LevelMesh& lm = g.mesh;
            std::vector<uint8_t>& fresh_made = made_fresh;
            const size_t gi = size_t(&g - groups.data());
            if (known(gi)) {
                // (the model's part made for an earlier car: its buffers, levels and ray-tracing structure; this car's material)
                CastleMeshGpu s = g_car_part_cache[keys[gi]];
                s.tex_albedo = lm.tex_albedo; s.tex_normal = lm.tex_normal; s.tint = lm.tint; s.fallback = lm.fallback;
                s.emissive = glm::vec4(lm.emissive, lm.full_emissive ? (lm.lit_by_day ? 2.0f : 1.0f) : 0.0f);
                made.push_back(s); fresh_made.push_back(0);
            } else if (pool_only) {
                made.emplace_back();
                fresh_made.push_back(0);
            } else { made.push_back(make_mesh_part(lm)); fresh_made.push_back(1); }
            kinds.push_back(uint8_t(car_lamps::section_of(g.name)));      // (which lamp section, if any: engine/car_lamps.h)
            bounds.push_back({ lm.bmin, lm.bmax });
            paints.push_back(g.name == "s_paint" ? 1 : 0);
            if (keep && dmodel_new) {
                CarDamageState::Model::Part P;
                P.offset = jeep_draw_.size() - J.draw_first + n;
                P.piece = part < 0 ? 0 : part;
                P.inner=g.name==car_underbody::frame || g.name==car_underbody::steel;
                P.paint=g.name.ends_with("_paint") || g.name.ends_with("_paint_dark");
                P.verts.resize(lm.verts.size());
                std::memcpy(P.verts.data(), lm.verts.data(), lm.verts.size() * sizeof(Vertex));
                P.idx = lm.idx;
                if (P.paint || lm.tex_albedo == -6 || lm.tex_albedo == -13 || lm.tex_albedo == -14 ||
                    g.name == "s_carbon" || g.name == "s_titanium" || g.name == "j_steel") {
                    P.sheet = true;      // (what a bullet is traced against: CarDamageState::Model::sheets)
                }
                dmodel->parts.push_back(std::move(P));
            }
            if (pool_only && !known(gi)) {
                made.back()=stage_vehicle_part(std::move(lm),kind);
                if (!keys[gi].empty()) g_car_part_cache[keys[gi]]=made.back();
            }
            if (keep && dmodel_new && made.back().vehicle_slot)      // (one packed copy for the card and the damage)
                dmodel->parts.back().spare=vehicle_uploads_[made.back().vehicle_slot-1]->kept;
            ++n;
        }
        drop_prepared_mesh_lods();
        if (!pool_only) build_mesh_part_blas(made, true);      // (compacted once built: state/part_blas.h - the records are copied whole below, or with their blas_id)
        if (!pool_only) {
            size_t k = 0;
            for (auto& g : groups) {
                if (g.mesh.idx.empty()) continue;
                const size_t gi = size_t(&g - groups.data());
                if (made_fresh[k]) { jeep_owned_.push_back(made[k]); if (!keys[gi].empty()) g_car_part_cache[keys[gi]] = made[k]; }
                ++k;
            }
        }
        for (int c = 0; c < copies; ++c)
            for (size_t i = 0; i < made.size(); ++i) { jeep_draw_.push_back(made[i]); J.local.push_back(bounds[i]); J.kind.push_back(kinds[i]); J.painted.push_back(paints[i]); }
        return n;
    };
    auto add_file = [&](const std::string& path, int copies) { return add_groups(car_mesh_groups(path), copies, -1, false); };
    // THE DOORS AS SOLID THINGS (2026-12-22, engine/car_door.h): taken out below the window's edge, with the window's pane;
    // their edges, their lining and the opening's faces closed. VIBE_NO_SOLID_DOORS=1: cut out by the box alone, as before.
    std::vector<game::MeshGroup> door_groups[2];
    const bool solid_doors = has_doors && !std::getenv("VIBE_NO_SOLID_DOORS");
    if (solid_doors) {
        const std::string key = base + "|" + json;
        const auto known = g_mesh_file_cache_on ? g_door_cache.find(key) : g_door_cache.end();
        car_door::Report d;
        if (known != g_door_cache.end()) { d = known->second.report; body_groups = known->second.body; for (int sd = 0; sd < 2; ++sd) door_groups[sd] = known->second.door[sd]; }
        else {
            d = car_door::take(body_groups, shape, [&](const std::string& n) { return jmat(n)->tex == -3; }, door_groups);
            if (g_mesh_file_cache_on) g_door_cache[key] = { d, body_groups, { door_groups[0], door_groups[1] } };
        }
        for (int sd = 0; sd < 2; ++sd) J.door_top[sd] = d.top[sd];
        log::infof("[jeep] %s: doors, waist %.2f m, %.0f mm thick, %d + %d triangles for the edges, %d + %d for the lining", dir.c_str(),
                   double(d.waist[0]), double(d.thick[0]) * 1000.0, d.edge[0], d.edge[1], d.lining[0], d.lining[1]);
    } JTM();
    // THE WINDOWS (2026-11-28): the glass taken out of the body, the doors and the tailgate - one part a window
    // (car_damage::window_of: the windscreen, the rear window, a door's, a rear side window), so that each breaks
    // by itself and a door's can be wound down. Drawn after the caps (jeep_place). VIBE_NO_CAR_GLASS=1: as before.
    const auto body_piece = [&](const glm::vec3& c) -> int {      // (what is left of the body holds no door: a pillar in the door's box is the car's)
        const int p = piece_of(c);
        return solid_doors && (p == car_damage::kDoorL || p == car_damage::kDoorR) ? int(car_damage::kFixed) : p;
    };
    std::vector<game::MeshGroup> win_groups(car_damage::kWindows);
    int win_host[car_damage::kWindows] = {};
    if (!std::getenv("VIBE_NO_CAR_GLASS"))
        for (auto* from : { &body_groups, &door_groups[0], &door_groups[1] })
        for (auto& g : *from) {
            if (jmat(g.name)->tex != -3) continue;
            game::LevelMesh& lm = g.mesh;
            std::vector<uint32_t> keep;
            for (size_t t = 0; t + 2 < lm.idx.size(); t += 3) {
                const glm::vec3 a = lm.verts[lm.idx[t]].p, b = lm.verts[lm.idx[t + 1]].p, e = lm.verts[lm.idx[t + 2]].p;
                const glm::vec3 c = (a + b + e) / 3.0f;
                const int pc = from == &body_groups ? body_piece(c) : from == &door_groups[0] ? int(car_damage::kDoorL) : int(car_damage::kDoorR);
                const int w = car_damage::window_of(c, glm::cross(b - a, e - a), pc);
                if (w < 0) { keep.insert(keep.end(), { lm.idx[t], lm.idx[t + 1], lm.idx[t + 2] }); continue; }
                game::MeshGroup& wg = win_groups[size_t(w)];
                if (wg.name.empty()) wg.name = g.name;
                if (pc == car_damage::kDoorL || pc == car_damage::kDoorR || pc == car_damage::kBoot) win_host[w] = pc;
                for (int k = 0; k < 3; ++k) { wg.mesh.idx.push_back(uint32_t(wg.mesh.verts.size())); wg.mesh.verts.push_back(lm.verts[lm.idx[t + size_t(k)]]); }
            }
            lm.idx.swap(keep);
        }
    // Classify each triangle once. Preserve the previous piece, material
    // and first-use vertex ordering, including vertices shared across cuts.
    auto pieces = game::partition_mesh_groups<car_damage::kPieces>(std::move(body_groups),body_piece);
    for (int sd = 0; sd < 2; ++sd)
        for (auto& g : door_groups[sd]) if (!g.mesh.idx.empty()) pieces[size_t(car_damage::kDoorL + sd)].push_back(std::move(g));
    // Keep the entire plate on one panel even when a seam runs across it.
    const auto plates = car_plate::mounts(dir);
    for (auto mount : {plates.front, plates.rear}) {
        if (mount.z == 0.f) continue;
        const int host = piece_of(glm::vec3(mount.x, mount.y, mount.z));
        pieces[host].push_back(car_plate::make(mount));
    }
    if (fitted) {
        auto kit = car_mesh_groups(dir.substr(0, slash) + ".mesh");
        if (kit.empty()) {
            log::warnf("[jeep] missing equipment for %s", dir.c_str());
            if (dmodel_new && cdmg_) cdmg_->models.erase(dir);
            delete jp;
            return nullptr;
        }
        for (auto& group : kit) pieces[0].push_back(std::move(group));
    }
    // Keep these parts on the fixed skin, outside the panel cutter and
    // the collision outline. They share the car's existing deformation.
    if (!pieces[0].empty()) {
        const auto rear=json_nums(js,"wheel_width_rear");
        auto parts=car_underbody::build(shape,J.wheel_width,rear.empty()?J.wheel_width:rear.front(),
            dmodel?dmodel->deck_y:shape.lo.y,car_structure::layout(dir),J.tune.front_drive);
        if (!parts.structure.empty()) pieces[0].push_back(car_underbody::group(car_underbody::frame,std::move(parts.structure)));
        if (!parts.metal.empty()) pieces[0].push_back(car_underbody::group(car_underbody::steel,std::move(parts.metal)));
    }
    J.n_body = add_groups(std::move(pieces[0]), 1, 0, true);
    const bool rear_own = !json_nums(js, "wheel_rear_mesh").empty();      // (2026-12-05: twin rear tyres of the front's size - the refueller: wheel_rear.mesh, no lift)
    if (J.rear_lift > 0.0f || rear_own) {
        // (wheel_rear.mesh: the same groups in the same order - the two rear wheels are its copies)
        const size_t mark = jeep_draw_.size(), marks = J.local.size();
        J.n_wheel = add_file(base + "/wheel.mesh", 2);
        const size_t nr = add_file(base + "/wheel_rear.mesh", 2);
        if (nr != J.n_wheel) {
            log::warnf("[jeep] %s/wheel_rear.mesh has %zu parts, wheel.mesh %zu: the front wheel all round", dir.c_str(), nr, J.n_wheel);
            jeep_draw_.resize(mark); J.local.resize(marks); J.painted.resize(marks);
            J.wheel_pos[2].y += J.rear_lift; J.wheel_pos[3].y += J.rear_lift; J.rear_lift = 0.0f;
            J.n_wheel = add_file(base + "/wheel.mesh", 4);
        }
    } else
    J.n_wheel = add_file(base + "/wheel.mesh", 4);
    // WHAT DOES NOT TURN WITH THE WHEEL (2026-12-04, the owner: "brake calipers are rotating with wheels"): the
    // parts of the wheel's file that sit on the hub carrier - the caliper - are drawn without the wheel's spin
    // (jeep_place, "the hub carrier"): they go up and down with the suspension and steer with the wheel.
    J.wheel_hub = 0;
    {
        size_t k = 0;
        for (auto& g : car_mesh_groups(base + "/wheel.mesh")) {
            if (g.mesh.idx.empty()) continue;
            if (g.name == "s_caliper" && k < 32) J.wheel_hub |= 1u << k;
            ++k;
        }
    }
    J.n_steer = add_file(base + "/steering.mesh", 1);
    if (!J.n_body || !J.n_wheel) {
        log::warnf("[jeep] %s/*.mesh missing - no such car", dir.c_str()); jeep_draw_.resize(J.draw_first);
        if (dmodel_new && cdmg_) cdmg_->models.erase(dir);
        delete jp; return nullptr;
    } JTM();
    J.loaded = true;
    J.lights_on = std::getenv("VIBE_TEST_JEEP_LIGHTS") != nullptr;
    J.hip = J.seat + glm::vec3(0.0f, -0.52f, 0.0f);
    J.hip = v3(json_nums(js, "hip_driver"), 0, J.hip);
    if (auto v = json_nums(js, "legs"); !v.empty()) J.legs = glm::clamp(v[0], 0.0f, 1.0f);
    if (auto p = json_nums(js, "pedal_gas"), f = json_nums(js, "floor_y"), r = json_nums(js, "foot_rest"); p.size() >= 3 && !f.empty() && r.size() >= 2) {
        J.pedal = glm::vec3(p[0], p[1], p[2]); J.floor_y = f[0]; J.foot_rest = glm::vec2(r[0], r[1]); J.has_feet = true;
    } JTM();
    if (auto v = json_nums(js, "seat_back_deg"); !v.empty()) J.back_deg = glm::clamp(v[0], 0.0f, 40.0f);
    if (const npc::CarEntryKind* ek = npc::car_entry_kind(dir.substr(dir.find_last_of("/\\") + 1).c_str())) {      // (getting in and out: car_entry.cpp)
        J.entry_variant = ek->variant; J.entry_handle_up = ek->handle_up; J.entry_t_in = ek->t_in;
        J.lean_rad = glm::radians(ek->lean_deg); J.lean_out = ek->lean_out;
        if (ek->door_deg > 0.0f) J.door_open_rad = glm::radians(ek->door_deg);
    } JTM();
    if (J.n_steer) {
        float r = 0.0f;
        for (size_t i = J.n_body + 4 * J.n_wheel; i < J.local.size(); ++i)
            r = std::max({ r, std::abs(J.local[i].first.x), std::abs(J.local[i].second.x) });
        if (r > 0.08f) J.rim_r = r - 0.015f;
    } JTM();
    // the doors, then the other pieces (car_damage::Piece order), each with its bounds
    for (int p = car_damage::kDoorL; p < car_damage::kPieces; ++p) {
        if ((p <= car_damage::kDoorR && !has_doors) || (p >= car_damage::kBumperF && !has_pieces)) continue;
        const size_t first = J.local.size();
        const size_t n = add_groups(std::move(pieces[p]), 1, p, true);
        if (p <= car_damage::kDoorR) J.n_door[p - 1] = n; else J.n_piece[p] = n;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (size_t i = first; i < J.local.size(); ++i) { lo = glm::min(lo, J.local[i].first); hi = glm::max(hi, J.local[i].second); }
        if (n) { J.piece_lo[p] = lo; J.piece_hi[p] = hi; }
        // (a door's hinge: down its front edge - forward is -z - a little inside its outer skin)
        if (n && p <= car_damage::kDoorR) J.door_hinge[p - 1] = glm::vec3(p == car_damage::kDoorL ? lo.x + 0.06f : hi.x - 0.06f, 0.0f, lo.z + 0.02f);
        if (n && dmodel_new) { dmodel->pieces.has[p] = true; dmodel->pieces.c[p] = 0.5f * (lo + hi); dmodel->pieces.h[p] = 0.5f * (hi - lo); }
    } JTM();
    // WHAT IS BEHIND A PIECE (2026-12-09; was CAPS, 2026-11-27): the skin is one sheet, so where a piece came off there
    // was a hole into the dark inside of the body. Behind each piece that can come off a few of the real parts stand -
    // the crash beam and radiator behind a bumper, the engine and the strut towers under the bonnet, the arch liner and
    // the strut in a wing, the sill and pillars of a door, the spare wheel in the boot - plain dark metal, never out of
    // the car's outline (engine/car_inner_parts.h; before: one dark box each, which stuck out). Drawn only once the
    // piece is gone (car_cap_m). In jeep_draw_ after the pieces: one part each, doors first.
    // Slot zero precedes the panel caps. Four independent wheel wells,
    // ordered FL, FR, RL, RR. No suspension geometry on intact wheels.
    const bool corners=J.wheel_radius>=.08f && J.wheel_width>0 &&
        std::all_of(J.wheel_pos,J.wheel_pos+4,[](glm::vec3 p){return std::abs(p.x)>.13f;});
    for (int slot = corners ? -4:car_damage::kDoorL; slot < car_damage::kPieces; ++slot) {
        if (slot==0) continue;
        const int p=std::max(0,slot);
        if ((splitter || open_wing || gt_wing) && p==car_damage::kGrille) continue;
        if (p == car_damage::kMirrorL || p == car_damage::kMirrorR) continue;
        if (solid_doors && (p == car_damage::kDoorL || p == car_damage::kDoorR)) continue;      // (the opening has its own faces: car_door.h)
        if (p && !(p <= car_damage::kDoorR ? J.n_door[p - 1] : J.n_piece[p])) continue;
        car_inner::In in;
        in.piece = p; in.lo = J.piece_lo[p]; in.hi = J.piece_hi[p];
        for (int w = 0; w < 4; ++w) in.wheel[w] = J.wheel_pos[w];
        in.wheel_r = J.wheel_radius; in.wheel_w = J.wheel_width;
        in.rear_engine=car_structure::layout(J.dir).aft;
        const int corner=slot+4;
        const car_inner::Mesh im = p ? car_inner::build(in) :
            car_inner::broken_corner(in.wheel[corner],in.wheel_r,in.wheel_w,
                                     corner<2 ? J.tune.front_drive>0:J.tune.front_drive<1);
        if (im.empty()) continue;
        game::LevelMesh lm;
        glm::vec3 a(1e9f), b(-1e9f);
        for (size_t i = 0; i < im.p.size(); ++i) {
            game::LevelVertex v{}; v.p = im.p[i]; v.n = im.n[i]; v.u = im.p[i].x + im.p[i].z; v.v = im.p[i].y;
            lm.verts.push_back(v); a = glm::min(a, im.p[i]); b = glm::max(b, im.p[i]);
        }
        lm.idx = im.idx;
        lm.tex_albedo = lm.tex_normal = -1;
        lm.tint = lm.fallback = glm::vec3(0.075f, 0.075f, 0.08f);      // (plain dark steel: dark, but read as metal parts, not a hole)
        lm.relief = 0.0f;
        lm.bmin = a; lm.bmax = b;
        // (2026-12-12, the owner: "no weird hidden panels underneath": these parts stood where they were built while the
        //  body round them was crushed - a crash beam and radiator half a metre ahead of a crushed nose, the strut towers
        //  through a folded wing. They are now bent with the body: one of the model's bending parts, bound to its cage and
        //  dented by its marks like the skin; `inner` keeps them out of the cage's own outline.)
        if (dmodel_new) {
            CarDamageState::Model::Part P;
            P.offset = jeep_draw_.size() - J.draw_first;
            P.piece = 0; P.inner = true;
            if (!p) {
                P.corner=corner; P.pivot=in.wheel[corner]; P.radius=in.wheel_r;
            } else if (p==(in.rear_engine ? car_damage::kBoot:car_damage::kBonnet)) {
                P.power_unit=true; P.rear=in.rear_engine;
                P.pivot=.5f*(in.lo+in.hi); P.extent=.5f*(in.hi-in.lo);
            }
            P.verts.resize(lm.verts.size());
            std::memcpy(P.verts.data(), lm.verts.data(), lm.verts.size() * sizeof(Vertex));
            P.idx = lm.idx;
            dmodel->parts.push_back(std::move(P));
        }
        if (full) {
            std::vector<CastleMeshGpu> made{ make_mesh_part(lm) };
            build_mesh_part_blas(made, true);      // (compacted: state/part_blas.h)
            jeep_owned_.push_back(made[0]);
            jeep_draw_.push_back(made[0]);
        } else {
            jeep_draw_.push_back(stage_vehicle_part(std::move(lm),-1));
            if (dmodel_new) dmodel->parts.back().spare=vehicle_uploads_.back()->kept;
        }
        J.local.push_back({ a, b }); J.kind.push_back(0); J.painted.push_back(0);
        ++J.n_cap[p];
    } JTM();
    // the windows' parts (after the caps), each with its bounds and the piece that holds it
    for (int w = 0; w < car_damage::kWindows; ++w) {
        if (win_groups[size_t(w)].mesh.idx.empty()) continue;
        const size_t first = J.local.size();
        const size_t parts_was = dmodel ? dmodel->parts.size() : 0;
        J.n_win[w] = add_groups({ win_groups[size_t(w)] }, 1, -1, true);      // (2026-12-12: bent with the body - a crushed pillar took its frame away from a pane that stood as built)
        if (dmodel_new) for (size_t i = parts_was; i < dmodel->parts.size(); ++i) dmodel->parts[i].inner = true;      // (glass is no part of the cage's outline - as before)
        if (!J.n_win[w]) continue;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (size_t i = first; i < J.local.size(); ++i) { lo = glm::min(lo, J.local[i].first); hi = glm::max(hi, J.local[i].second); }
        J.win_lo[w] = lo; J.win_hi[w] = hi; J.win_host[w] = win_host[w];
        if (dmodel_new) { dmodel->pieces.whas[w] = true; dmodel->pieces.wc[w] = 0.5f * (lo + hi); dmodel->pieces.wh[w] = 0.5f * (hi - lo); }
    } JTM();
    // MACHINES (2026-12-05, engine/machine_drive.h; after the windows): a third (fourth) axle's wheels - car.json
    // "axles_extra": metres behind the rear axle - copies of the rear wheel; an articulated machine's front half -
    // "front_pivot", front.mesh. The physics keeps its four wheels; these are drawn (jeep_place).
    if (const auto xa = json_nums(js, "axles_extra"); !xa.empty()) {
        J.n_xaxle = std::min<size_t>(xa.size(), 2);
        for (size_t a = 0; a < J.n_xaxle; ++a) J.xaxle_dz[a] = xa[a];
        J.n_xwheel = add_file(dir + ((J.rear_lift > 0.0f || rear_own) ? "/wheel_rear.mesh" : "/wheel.mesh"), int(2 * J.n_xaxle));
        if (!J.n_xwheel) J.n_xaxle = 0;
    }
    if (const auto fp = json_nums(js, "front_pivot"); fp.size() >= 3) {
        J.front_pivot = glm::vec3(fp[0], fp[1], fp[2]);
        J.n_front = add_file(dir + "/front.mesh", 1);
    } JTM();
    log::infof("[jeep] %s windows (parts): front %zu, rear %zu (on %d), doors %zu %zu, rear sides %zu %zu", dir.c_str(), J.n_win[0], J.n_win[1], J.win_host[1], J.n_win[2], J.n_win[3], J.n_win[4], J.n_win[5]);
    if (dmodel_new) {
        auto& pc=dmodel->pieces;
        pc.wheel_r=J.wheel_radius;
        pc.wheel_width=J.wheel_width;
        if (const auto v=json_nums(js,"wheel_radius_rear"); !v.empty()) pc.rear_r=v[0];
        if (const auto v=json_nums(js,"wheel_width_rear"); !v.empty()) pc.rear_width=v[0];
        for (int i=0;i<4;++i) {
            pc.wheel[i]=J.wheel_pos[i];
            // Undo the suspension proxy's offset to hit the visible hub.
            if (i>=2) pc.wheel[i].y+=J.rear_lift;
        }
        pc.rear_engine=car_structure::layout(J.dir).aft;
        if (!g_mesh_file_cache_on) dmodel->pack_spare(pack_vehicle_parts());      // (at start-up all of them at once, when their cages are made)
    } JTM();
    for (int i = 0; i < 4; ++i) J.tune.wheel_pos[i] = J.wheel_pos[i];
    J.tune.wheel_radius = J.wheel_radius; J.tune.wheel_width = J.wheel_width;
    J.tune.boxes = J.boxes;
    log::infof("[jeep] %s loaded: %zu body parts, %zu wheel parts, %zu steering parts, %zu collision boxes; pieces (parts): doors %zu %zu, bumpers %zu %zu, bonnet %zu, mirrors %zu %zu, boot %zu (%s), wings %zu %zu, grille %zu (bonnet top %.2f m, boot top %.2f m, hull %.2f m)", dir.c_str(), J.n_body, J.n_wheel, J.n_steer, J.boxes.size(),
               J.n_door[0], J.n_door[1], J.n_piece[3], J.n_piece[4], J.n_piece[5], J.n_piece[6], J.n_piece[7], J.n_piece[8], shape.boot == 1 ? "lid" : shape.boot == 2 ? "tailgate" : "none",
               J.n_piece[9], J.n_piece[10], J.n_piece[car_damage::kGrille], double(shape.bonnet_y), double(shape.boot_y), double(shape.hull_x));
    loader::pump();          // (start-up: the loading screen keeps moving between two cars)
    return jp;
}

void VulkanEngine::destroy_jeep() {
    car_damage_destroy();                   // (the damaged cars' own meshes, the fallen pieces: car_damage.cpp)
    for (JeepState* c : jeep_all_) if (c->patch_busy && c->patch_job.valid()) c->patch_job.wait();
    if (physics_ && jeep_) physics_->vehicle_remove();
    for (auto& t : vehicle_uploads_) if (t->coming) jeep_owned_.push_back(t->next);
    vehicle_stream_.reset(); vehicle_uploads_.clear();      // (joins its workers)
    jeep_draw_.clear();
    destroy_mesh_parts(jeep_owned_);
    ++g_car_part_gen;      // (the shared car parts' cache: their buffers were jeep_owned_'s)
    for (JeepState* c : jeep_all_) delete c;
    delete TOW_MODEL; g_tow_model = nullptr;
    delete POLICE_MODEL; g_police_model = nullptr;
    for (auto& m : g_reserve) { delete static_cast<JeepState*>(m); m=nullptr; }
    delete ROLLER_MODEL; g_roller_model = nullptr; g_spot_cars.clear(); g_yard_truck = nullptr;
    if (audio_) for (auto& kv : car_voices_) world_sound_->engine_stop(kv.second);
    if (audio_) for (auto& kv : g_roll) world_sound_->source_stop(kv.second);
    g_roll.clear();
    pilot_audio_stop();
    car_voices_.clear();
    if (cars_x_) {
        if (audio_) for (auto& kv : cars_x_->sirens) world_sound_->source_stop(kv.second.src);
        cars_x_->sirens.clear();
        for (auto& axle : cars_x_->tread) {
            if (audio_ && axle.stream) world_sound_->stream_stop(axle.stream);
            axle.stream=0;
            axle.contact={};
            axle.tail=0;
        }
        if (audio_ && cars_x_->road_snd) world_sound_->stream_stop(cars_x_->road_snd);
        cars_x_->road_snd = 0;
    }
    for (NpcCar& c : npc_cars_) delete c.car;
    npc_cars_.clear();
    jeep_all_.clear();
    jeep_ = nullptr;
}

// A car standing somewhere, not simulated: its parts where they would be at rest.
void VulkanEngine::jeep_park(JeepState& J, glm::vec3 pos, float yaw) {
    J.st = PhysicsWorld::VehicleState{};
    J.st.body = glm::translate(glm::mat4(1.0f), pos) * glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    for (int i = 0; i < 4; ++i) J.st.wheel[i] = J.st.body * glm::translate(glm::mat4(1.0f), J.wheel_pos[i]);
    J.body_prev = J.st.body;
    J.posed = true;
    jeep_place(J, J.st, 0.0f);
}

// WHAT A WHEEL STANDS ON at (x, z): the same ground the simulated car's physics is given
// (jeep_feed_world) - inside the home tile its own heightfield, outside the world's formula with
// the road's shelf and crown; a paved place (drive_pads_) and the kerb round it; a bridge's deck.
// Cars that are placed rather than simulated (the NPC traffic, a car standing where it was left,
// one that is struck and slides) stand on this too, so that they are neither in the road nor
// over it (2026-11-27: the NPC cars took their height from the course's centre line, which runs
// in 20 m pieces and knows nothing of a bridge's deck or a region's ground).
float VulkanEngine::car_ground(float x, float z) const {
    float gh = (std::abs(x) < 1022.0f && std::abs(z) < 1022.0f) ? sample_terrain_height(x, z) : world_ground_height(x, z, rt_.water_level, 9);
    for (const DrivePad& p : drive_pads_) {
        const float dx = std::max({ p.x0 - x, x - p.x1, 0.0f }), dz = std::max({ p.z0 - z, z - p.z1, 0.0f });
        const float d = std::sqrt(dx * dx + dz * dz);
        if (d > 1.5f) continue;
        const float t = glm::clamp((x - p.x0) / std::max(p.x1 - p.x0, 0.01f), 0.0f, 1.0f);
        gh = std::max(gh, glm::mix(glm::mix(p.h0, p.h1, t), gh, d / 1.5f));
    }
    if (float dh = 0.0f; highway::deck(x, z, dh)) gh = std::max(gh, dh);
    return gh;
}

// WHAT A PERSON'S FOOT STANDS ON (2026-11-30, "sometimes people walk above the ground"). Not
// car_ground: that makes a ramp 1.5 m wide round every paved pad, so that a wheel rolls on and
// off it - and a person who walked beside a pad that lies above the land walked up that ramp,
// which nobody sees: in the air, by as much as the pad is high. And it puts whoever passes
// UNDER a bridge on top of its deck. Here a pad is what is seen: its top inside its edge (and
// the 0.25 m of a step's tread outside it, so that a foot does not drop at the last stride),
// the land outside; and a bridge's deck only where it is within 1.2 m of the land (the ends of
// a bridge, an embankment) - under a span one walks on the land.
float VulkanEngine::people_ground(float x, float z) const {
    float gh = (std::abs(x) < 1022.0f && std::abs(z) < 1022.0f) ? sample_terrain_height(x, z) : world_ground_height(x, z, rt_.water_level, 9);
    const float land = gh;
    for (const DrivePad& p : drive_pads_) {
        const float dx = std::max({ p.x0 - x, x - p.x1, 0.0f }), dz = std::max({ p.z0 - z, z - p.z1, 0.0f });
        if (std::max(dx, dz) > 0.25f) continue;
        const float t = glm::clamp((x - p.x0) / std::max(p.x1 - p.x0, 0.01f), 0.0f, 1.0f);
        gh = std::max(gh, glm::mix(p.h0, p.h1, t));
    }
    if (float dh = 0.0f; highway::deck(x, z, dh) && dh < land + 1.2f) gh = std::max(gh, dh);
    // (a road's pavement - engine/road_walk.h Floor, laid by bridges.cpp place_road_walks: the kerb and the footway as drawn)
    if (float wh = 0.0f; road_walk_floor().at(x, z, wh)) gh = std::max(gh, wh);
    return npc_ ? npc_->bus_floor({x,z},gh) : gh;
}

// A car standing on that ground at (pos.x, pos.z), turned by `yaw` (as jeep_park): the ground is
// found under each of its four wheels, and the body lies on the plane through them - height,
// pitch along it and roll across it. `tilt` (if given) gets (pitch, roll) in radians.
glm::mat4 VulkanEngine::car_on_ground(const JeepState& J, glm::vec3 pos, float yaw, glm::vec2* tilt) const {
    const glm::mat4 R = glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    float h[4];
    for (int w = 0; w < 4; ++w) {
        const glm::vec3 p = glm::vec3(R * glm::vec4(J.wheel_pos[w].x, 0.0f, J.wheel_pos[w].z, 0.0f));
        h[w] = car_ground(pos.x + p.x, pos.z + p.z);
    }
    const float zf = 0.5f * (J.wheel_pos[0].z + J.wheel_pos[1].z), zr = 0.5f * (J.wheel_pos[2].z + J.wheel_pos[3].z);
    const float xl = 0.5f * (J.wheel_pos[0].x + J.wheel_pos[2].x), xr = 0.5f * (J.wheel_pos[1].x + J.wheel_pos[3].x);
    const float hf = 0.5f * (h[0] + h[1]), hr = 0.5f * (h[2] + h[3]), hl = 0.5f * (h[0] + h[2]), hri = 0.5f * (h[1] + h[3]);
    const float base = std::max(std::abs(zr - zf), 0.5f), track = std::max(std::abs(xr - xl), 0.5f);
    // (front is -z: a front higher than the rear is the nose up, a positive turn about +x;
    //  the right side higher is a positive turn about +z)
    const float pitch = std::atan2(hf - hr, base), roll = std::atan2(hri - hl, track);
    // (the height of the plane under the origin)
    const float y = hr + (hf - hr) * (0.0f - zr) / (zf - zr != 0.0f ? zf - zr : 1.0f) + (hri - hl) * (0.0f - 0.5f * (xl + xr)) / track;
    if (tilt) *tilt = glm::vec2(pitch, roll);
    return glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, y, pos.z)) * R *
           glm::rotate(glm::mat4(1.0f), pitch, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), roll, glm::vec3(0.0f, 0.0f, 1.0f));
}

// A car standing on the ground where it is put (car_on_ground), not simulated.
void VulkanEngine::car_settle(JeepState& J, glm::vec3 pos, float yaw) {
    jeep_park(J, pos, yaw);
    J.st.body = car_on_ground(J, pos, yaw);
    for (int i = 0; i < 4; ++i) J.st.wheel[i] = J.st.body * glm::translate(glm::mat4(1.0f), J.wheel_pos[i]);
    J.body_prev = J.st.body;
    jeep_place(J, J.st, 0.0f);
}

// The simulated car: made in the physics where it stands.
void VulkanEngine::jeep_spawn() {

    JeepState& J = *jeep_;
    if (!J.loaded || !physics_ || !launch_site_placed_) return;
    if (!J.posed) return;
    PhysicsWorld::VehicleDesc d = J.tune;
    const glm::vec3 p(J.st.body[3]);
    const glm::vec3 f0 = -glm::vec3(J.st.body[2]);
    d.position = p + glm::vec3(0.0f, 0.12f, 0.0f);
    d.yaw = std::atan2(-f0.x, -f0.z);
    J.spawned = physics_->vehicle_create(d) != 0;
    // (a car with dents is made with them: its cage starts in its bent shape, standing still - car_damage.cpp)
    if (J.spawned && cdmg_ && physics_->vehicle_is_cage())
        if (auto* C = cdmg_->car(J, false)) {
            std::vector<float> rest;
            for (const auto& b : C->st.cage.beams) rest.push_back(b.rest);
            physics_->vehicle_set_cage_shape(rest, C->st.cage.pos);
        }
    J.patch_valid = false; J.patch_centre = glm::vec2(1e9f); J.obst_centre = glm::vec2(1e9f);
    if (J.spawned) {
        physics_->vehicle_state(J.st);
        J.body_prev = J.st.body;
        log::infof("[jeep] parked at (%.1f, %.1f, %.1f)", p.x, p.y, p.z);
    }
}

// The ground and the obstacles Jolt needs round the jeep (see the file's header).
// A car's ground patch (jeep_feed_world): patch_rows fills rows [j0, j1) of the patch round `c`, the same on any thread.
void VulkanEngine::JeepState::patch_start(Patch& P, glm::vec2 c) {
    P.centre = c;
    P.org = c - glm::vec2(0.5f * float(kPatchN - 1) * kPatchCell);
    P.h.resize(size_t(kPatchN) * kPatchN);
}
void VulkanEngine::JeepState::patch_rows(Patch& P, int j0, int j1, float wl, const std::vector<DrivePad>& pads, int my_line) {
    for (int j = j0; j < j1; ++j)
        for (int i = 0; i < kPatchN; ++i) {
            const float x = P.org.x + float(i) * kPatchCell, z = P.org.y + float(j) * kPatchCell;
            // (inside the home tile its own heightfield is the ground: a hole here)
            float gh = (std::abs(x) < 1022.0f && std::abs(z) < 1022.0f) ? 1e30f : world_ground_height(x, z, wl, 9);
            // (paved places: their own height, and round them the ground comes up to
            //  it over a metre and a half - a kerb a wheel rolls over, not a wall)
            // (2026-12-05: here one cell further out than car_ground has it. The patch is read between samples
            //  2 m apart, and a sloping pad is also in the static cells as triangles with a sharp edge, which
            //  the wheels' rays see: the patch's slope from a sample on the pad to one 2 m out lay under the
            //  pad's edge - a step of up to the pad's height met in one physics step, the cage's kerb trip
            //  took the wheel's sideways speed and the car nearly stopped beside the road. Begun a cell
            //  sooner, the patch is never under the pad's edge.)
            if (gh < 1e29f)
                for (const DrivePad& p : pads) {
                    const float dx = std::max({ p.x0 - x, x - p.x1, 0.0f }), dz = std::max({ p.z0 - z, z - p.z1, 0.0f });
                    const float d = std::max(std::sqrt(dx * dx + dz * dz) - kPatchCell, 0.0f);
                    if (d > vehicle_ground::kerb_blend) continue;
                    const float t = glm::clamp((x - p.x0) / std::max(p.x1 - p.x0, 0.01f), 0.0f, 1.0f);
                    const float ph = glm::mix(p.h0, p.h1, t);
                    gh = std::max(gh, glm::mix(ph, gh, d / vehicle_ground::kerb_blend));
                }
            if (float dh = 0.0f; gh < 1e29f && highway::deck(x, z, dh)) gh = std::max(gh, dh);       // (a bridge's deck)
            if (float dh = 0.0f; gh < 1e29f && my_line >= 0 && highway::deck_of(my_line, x, z, dh)) gh = std::max(gh, dh);       // (the flyover it is on)
            P.h[size_t(j) * kPatchN + i] = gh;
        }
}
// THE FIRST PATCH STARTED WHILE THE PLAYER WALKS TO THE CAR (2026-12-05, stall2): the car within reach that is not
// the simulated one has its patch made on a background thread (prefetch_patch, every 8th frame on foot); when it is
// taken, jeep_feed_world uses it if it is for the same centre, road, pads and stored ground - waiting for the rest of
// it only when the player was quicker than the job (the job is ~150 ms on one thread; the walk takes seconds).
void VulkanEngine::JeepState::prefetch_patch(VulkanEngine& E) {
    auto& pre = patch_prefetch();
    // VIBE_NO_PATCH_PREFETCH=1: the first patch of a car is only made when it is taken (to compare)
    static const bool off = std::getenv("VIBE_NO_PATCH_PREFETCH") != nullptr;
    if (off || !E.jeep_ || (E.frame_number_ % 8u) != 0u) return;
    if (pre.valid() && pre.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;      // (one at a time)
    const JeepState* best = nullptr; float bd = 14.0f;
    for (const JeepState* c : E.jeep_all_) {
        if (c == E.jeep_ || !c->posed || (c->net_owner && c->net_driven)) continue;
        const float dd = car_reach(*c, E.player_.eye_position());
        if (dd < bd) { bd = dd; best = c; }
    }
    if (!best) return;
    const glm::vec3 pos(best->st.body[3]);
    const glm::vec2 c = glm::round(glm::vec2(pos.x, pos.z) / 16.0f) * 16.0f;
    const int line = highway::on_line(pos.x, pos.z, pos.y);
    const vehicle_ground::Source want{c, line, E.rt_.water_level, globe::chart_serial(),
                                      E.drive_pads_.size(), E.pkg_lists_gen()};
    auto& source = E.rg_->prefetch;
    source.check_pads(want, E.drive_pads_);
    if (pre.valid() && source.matches(want)) return;
    source.capture(want, E.drive_pads_);
    pre = std::async(std::launch::async, [c, wl = want.water, pads = source.local, line]() {
        jobs::Background bg;
        JeepState::Patch P;
        patch_start(P, c);
        patch_rows(P, 0, kPatchN, wl, pads, line);
        return P;
    });
}

void VulkanEngine::jeep_feed_world() {
    JeepState& J = *jeep_;
    const glm::vec3 pos(J.st.body[3]);
    const glm::vec2 p2(pos.x, pos.z);
    // -- the ground patch --
    const auto covered = [&](glm::vec2 c) { return vehicle_ground::covers(c,p2); };
    const glm::vec2 c = glm::round(p2 / 16.f) * 16.f;
    const int line = highway::on_line(pos.x,pos.z,pos.y);
    const vehicle_ground::Source want{c,line,rt_.water_level,globe::chart_serial(),
                                      drive_pads_.size(),pkg_lists_gen()};
    auto& source = rg_->vehicle;
    source.check_pads(want, drive_pads_);
    auto install = [&](JeepState::Patch P) {
        physics_->vehicle_set_ground(std::move(P.h), kPatchN, P.org, kPatchCell);
        J.patch_centre = P.centre;
        J.patch_valid = true;
    };
    // A changed tile can require new heights without invalidating the extent
    // of the current grid. Keep that grid under the wheels during the read.
    // Wait only on relocation or if the wheels would run off the old grid.
    if (J.patch_busy && J.patch_job.valid() && (!J.patch_valid || !covered(J.patch_centre) ||
        J.patch_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
        auto P = J.patch_job.get();
        J.patch_busy = false;
        if (J.patch_valid && covered(P.centre) && source.current(want)) install(std::move(P));
        else source.dirty = true; // changed again during the job, retry from the latest inputs
    }
    if (!covered(J.patch_centre) || source.chart != want.chart) J.patch_valid = false;
    if (!J.patch_busy && (!J.patch_valid || glm::distance(p2,J.patch_centre) > 48.f || !source.current(want))) {
        source.capture(want, drive_pads_);
        if (J.patch_valid) {
            J.patch_busy = true;
            J.patch_job = std::async(std::launch::async, [c, wl = want.water, pads = source.local, line]() {
                jobs::Background bg;
                JeepState::Patch P;
                JeepState::patch_start(P,c);
                JeepState::patch_rows(P,0,kPatchN,wl,pads,line);
                return P;
            });
        } else {
            // First ground after taking a car or teleporting must precede the physics step.
            CPU_SCOPE("+jeep-patch-wait");
            auto& pre = JeepState::patch_prefetch();
            rg_->prefetch.check_pads(want, drive_pads_);
            if (pre.valid() && rg_->prefetch.matches(want)) {
                install(pre.get());
            } else {
                JeepState::Patch P;
                JeepState::patch_start(P,c);
                jobs::parallel_for(kPatchN,4,[&](int j0,int j1) {
                    JeepState::patch_rows(P,j0,j1,want.water,source.local,line);
                });
                install(std::move(P));
            }
        }
    }
    // -- what stands near --
    const size_t sig = wv_cols_.size() * 31u + world_.aabbs.size() + lane_rock_cols_.size() * 7u + obj_cols_.size() * 19u + size_t(pkg_colliders_gen()) * 131u;
    if (glm::distance(p2, J.obst_centre) > 22.0f || sig != J.obst_sig) {
        CPU_SCOPE("+jeep-obst");
        J.obst_centre = p2; J.obst_sig = sig;
        std::vector<PhysicsWorld::OrientedBox> ob;
        const float reach = 70.0f;
        auto take = [&](const collision::AABB& a, ObstacleMaterial material=ObstacleMaterial::Concrete) {
            const glm::vec3 c = 0.5f * (a.min + a.max), h = 0.5f * (a.max - a.min);
            if (std::abs(c.x - pos.x) > reach + h.x || std::abs(c.z - pos.z) > reach + h.z) return;
            if (h.x > 400.0f || h.z > 400.0f) return;
            if (a.max.y < pos.y + 0.45f && (h.x > 0.24f && h.z > 0.24f) && (h.x > 2.0f || h.z > 2.0f)) return;       // (a floor under the wheels: that is the ground patch's, not a wall)
            ob.push_back({ c, h, 0.0f, material });
        };
        for (const auto& a : wv_cols_) take(a,ObstacleMaterial::Timber);
        for (size_t i=0;i<world_.aabbs.size();++i)
            // The streamed cap already supports the tyres and body.
            // A second upright box here would catch the bumper first.
            if (world_.aabbs[i].round!=road_rock::boulder && !ramp_wall::walk_boxes.contains(i)) take(world_.aabbs[i]);
        const auto& places = pkg_colliders();                      // (the place packages': package_stream.cpp)
        for (size_t i = 0; i < places.size(); ++i) if (!roadside::pole_col(i)) take(places[i]);      // (a lamp post that can fall is hw_rail_boxes')
        for (const auto& a : obj_cols_) take(a);                   // (object fields: objects.cpp)
        hw_rail_boxes(pos, reach, ob);
        // (the rock formations are in the physics world as their own surface: rock_formations_gpu.cpp)
        if (ob.size() > 900) ob.resize(900);
        physics_->vehicle_set_obstacles(ob.data(), ob.size());
    }
}

// Use at the jeep: in, or out. True when the key was taken.
bool VulkanEngine::jeep_use(bool instant) {
    if (car_entry_busy()) { if (instant) car_entry_cancel(); else car_entry_hurry(); return true; }      // (getting in or out: the key again makes it quicker; killed: it stops where it is)
    // (not "and spawned": when another player drives the car this machine had as its own, that
    //  copy is taken out and stays out while he owns it - the check locked this player out of
    //  every car: riding along, an empty one, an NPC's, even getting out as a passenger. The
    //  drive-in branch below spawns the car it takes.)
    if (!jeep_) return false;
    // Riding beside another player's driver: Use gets out, on the passenger's side.
    if (jeep_ride_ >= 0) {
        if (size_t(jeep_ride_) < jeep_all_.size()) {
            const JeepState& R = *jeep_all_[size_t(jeep_ride_)];
            glm::vec3 out = glm::vec3(R.st.body * glm::vec4(R.exit_right, 1.0f));
            out.y = std::max(out.y, sample_terrain_height(out.x, out.z)) + 1.0f;
            player_.position = out;
            player_.velocity = glm::vec3(0.0f);
            prev_player_position_ = player_.position;
        }
        jeep_ride_ = -1; ride_lean_ = 0.0f;
        return true;
    }
    if (!jeep_->driving) {
        // A distant AR target must not take the key away from a nearby door or
        // conversation, or let the fallback select another vehicle behind us.
        if (ar_vehicle_.mode != car_access::Mode::None && frame_number_ <= ar_vehicle_frame_ + 1) return false;
        return enter_target(nearby_car());
    }
    JeepState& J = *jeep_;
    if (!instant && car_entry_begin(J, false)) return true;
    glm::vec3 out = glm::vec3(J.st.body * glm::vec4(J.exit_left, 1.0f));
    out.y = std::max(out.y, sample_terrain_height(out.x, out.z)) + 1.0f;
    J.driving = false;
    player_.position = out;
    player_.velocity = glm::vec3(0.0f);
    prev_player_position_ = player_.position;
    J.burnout = false; physics_->vehicle_burnout(false);
    physics_->vehicle_input(0.0f, 0.0f, 0.0f, 1.0f);
    return true;
}

// The selection can come from the glasses or a transfer confirmed by the host.
bool VulkanEngine::jeep_enter(int selected) {
    if (!jeep_ || jeep_driving() || jeep_ride_ >= 0 || car_entry_busy()) return false;
    const auto target = fleet_access(selected);
    if (!target.within() || target.mode != car_access::Mode::Open) return false;
    JeepState* best = jeep_all_[size_t(selected)];
    if (best != jeep_) {
        if (jeep_->patch_busy && jeep_->patch_job.valid()) jeep_->patch_job.wait();
        jeep_->patch_busy = false;
        physics_->vehicle_remove();
        jeep_->spawned = false;
        jeep_ = best;
    }
    JeepState& J = *jeep_;
    J.net_owner = 0;
    J.net_driven = false;
    if (!J.spawned) {
        jeep_spawn();
        if (!J.spawned) return false;
        jeep_feed_world();
    }
    // (in by the door: car_entry.cpp - the walk, the handle, the door, the step in; at once when it is on its side)
    if (car_entry_begin(J, true)) { fly_mode_ = false; return true; }
    J.driving = true;
    J.net_mine = true;
    J.cam_init = false;
    J.cam_mode = 2;
    J.look_idle = 10.0f;
    fly_mode_ = false;
    return true;
}

// Grip, skid marks and tyre spray must agree on ground-level asphalt.
// Bruna's road and parking apron are baked into the natural height.
static bool paved_contact(glm::vec3 g, float ground) {
    // (a bridge's deck, also where it runs out onto the land and the ground is right under it)
    if (float dh = 0.0f; highway::deck(g.x,g.z,dh) && g.y > dh-.6f) return true;
    return northbank::on_pavement(g.x,g.z) || g.y>ground+.15f ||
           (globe::current().home && volcano::sample(g.x,g.z).road<volcano::half_width);
}

// Before the physics ticks: the driver's controls to the vehicle.
void VulkanEngine::jeep_tick(InputFrame& in, float dt) {
    cage_car::set_body_grip(rt_.car_body_grip);      // (the settings key car_body_grip, read live: the car body's own grip on the ground - engine/cage_car.h)
    if (!jeep_ || !jeep_->loaded || !physics_) return;
    tyre::set_brush_from_settings(!rt_.car_tyre_old);      // (the settings key car_tyre_old, read live: the tyre before the brush tyre - engine/tyre_brush.h; VIBE_TYRE_OLD=1 / VIBE_TYRE_BRUSH=1 overrule it)
    if (car_entry_busy()) {                 // (getting in or out: no walking, no shooting - car_entry.cpp moves the body)
        in.fwd = in.back = in.left = in.right = in.jump = in.sprint = in.crawl = false;
        in.move_x = in.move_y = 0.0f;
        in.fire = in.fire_held = in.alt_fire_held = false;
    }
    npc_car_test(in);                       // (VIBE_TEST_NPC_CAR: into a car of the NPC world, and away)
    npc_enter_test(in);                     // (VIBE_TEST_ENTER: to the nearest vehicle of a kind, in, and away)
    // (VIBE_TEST_RIDE=1: gets in beside the first driver another machine tells of - tests)
    if (static const bool tr = std::getenv("VIBE_TEST_RIDE") != nullptr; tr && jeep_ride_ < 0)
        for (size_t i = 0; i < jeep_all_.size(); ++i)
            if (jeep_all_[i]->posed && jeep_all_[i]->net_owner && jeep_all_[i]->net_driven) { jeep_ride_ = int(i); break; }
    // (VIBE_TEST_RIDE_IN=<car>[,<frame>]: in that car's other seat as a passenger from that frame, nobody driving it - tests: leaning out)
    if (static const char* ri = std::getenv("VIBE_TEST_RIDE_IN"); ri && jeep_ride_ < 0) {
        int car = 0, at = 150; std::sscanf(ri, "%d,%d", &car, &at);
        if (int(frame_number_) >= at && car >= 0 && size_t(car) < jeep_all_.size() && jeep_all_[size_t(car)]->posed) { jeep_ride_ = car; fly_mode_ = false; }
    }
    if (jeep_ride_ >= 0) {                  // (a passenger: looks round and may shoot, does not walk)
        in.fwd = in.back = in.left = in.right = in.jump = in.sprint = in.crawl = false;
        in.move_x = in.move_y = 0.0f;
        ride_tick(in, dt);                  // (leaning out of the window while aiming; the arc it may fire in: car_entry.cpp)
    }
    // VIBE_TEST_USE=<frame>: the use key at that frame (tests: into the car the player stands at).
    // (VIBE_TEST_USE=<frame>,<frame>: twice - in, and out again)
    static const int use_at2 = [] { int a = -1, b = -1; if (const char* s = std::getenv("VIBE_TEST_USE")) std::sscanf(s, "%d,%d", &a, &b); return b; }();
    if (static const int use_at = std::getenv("VIBE_TEST_USE") ? std::atoi(std::getenv("VIBE_TEST_USE")) : -1; (use_at >= 0 && int(frame_number_) == use_at) || (use_at2 >= 0 && int(frame_number_) == use_at2))
    {
        const bool used = weapon_pickup_use() || jeep_use();
        log::infof("[jeep] test: use -> %d; driving %d, %zu cars; spawned %d, the eye (%.1f, %.1f, %.1f), the car at (%.1f, %.1f, %.1f)", int(used), int(jeep_->driving), jeep_all_.size(), int(jeep_->spawned),
                   double(player_.eye_position().x), double(player_.eye_position().y), double(player_.eye_position().z), double(jeep_->st.body[3].x), double(jeep_->st.body[3].y), double(jeep_->st.body[3].z));
    }
    if (!jeep_->posed) {
        // Parked outside the pavilion: on the concrete in front of its terrace, in a row.
        if (!(launch_site_placed_ && globe::current().home)) return;
        vibe::fn_part([&] {
        for (size_t i = 0; i < jeep_all_.size(); ++i) {
            glm::vec3 p(office_pos_.x + 15.0f - 9.0f * float(i), 0.0f, office_pos_.z + 25.0f);
            float yaw = 1.5708f;
            const auto spot = std::find_if(g_spot_cars.begin(),g_spot_cars.end(),
                [&](const auto& item) { return item.first == jeep_all_[i]; });
            if (spot == g_spot_cars.end() && !parking_bays_.empty()) {
                // (spread over the bays, the same every run. Each car its own bay: with 42
                //  bays a step of 7 came round after six cars, and the seventh and eighth
                //  stood inside the first and second - so a taken bay is passed over)
                size_t bay = (3 + i * 7) % parking_bays_.size();
                for (size_t tries = 0; tries < parking_bays_.size(); ++tries) {
                    bool taken = false;
                    for (size_t j = 0; j < i && !taken; ++j)
                        taken = glm::distance(glm::vec3(jeep_all_[j]->st.body[3]) * glm::vec3(1.0f, 0.0f, 1.0f),
                                              glm::vec3(parking_bays_[bay].x, 0.0f, parking_bays_[bay].z)) < 1.0f;
                    // (nor where an NPC car stands or somebody walks just now - one stood on a man crossing the car
                    //  park: the shared space, vehicle_space_world.cpp. The bay's yaw turns the body, a View's the other way.)
                    if (!taken) { const glm::vec4 b = parking_bays_[bay]; taken = !vspace_free(glm::vec3(b.x, world_ground_height(b.x, b.z, rt_.water_level, 9), b.z), -b.w, 2.6f, 1.1f); }
                    if (!taken) break;
                    bay = (bay + 1) % parking_bays_.size();
                }
                const glm::vec4 b = parking_bays_[bay];
                p = glm::vec3(b.x, 0.0f, b.z); yaw = b.w;
            }
            // THE BANGERS' PLACES (2026-12-04, engine/banger.h): the k-th banger stands on line k of
            // assets/banger/spawns.txt when it has one (placement data: the dirt track's paddock may take them)
            if (banger::is_banger_dir(jeep_all_[i]->dir)) {
                static const std::vector<banger::Spawn> spawns = banger::load_spawns();
                size_t k = 0;
                for (size_t j = 0; j < i; ++j) k += banger::is_banger_dir(jeep_all_[j]->dir) ? 1u : 0u;
                if (k < spawns.size()) { p = glm::vec3(spawns[k].x, 0.0f, spawns[k].z); yaw = spawns[k].yaw; }
            }
            // THE HILL TRACK'S CARS (2026-12-04): in a row along its pull-out, nose downhill-way along the track
            // (highway::hill_pullout: its middle, the way along, the way out to its back edge).
            if (const auto it = std::find(g_hill_cars.begin(), g_hill_cars.end(), static_cast<const void*>(jeep_all_[i])); it != g_hill_cars.end()) {
                glm::vec2 c, along, out;
                if (highway::hill_pullout(c, along, out)) {
                    const float k = float(it - g_hill_cars.begin()) - 0.5f * float(g_hill_cars.size() - 1);
                    const glm::vec2 q = c + along * (6.2f * k) + out * 4.0f;
                    p = glm::vec3(q.x, 0.0f, q.y); yaw = std::atan2(-along.x, -along.y);
                }
            }
            // Map-specific vehicles have a fixed starting bay (x, z, yaw).
            if (spot != g_spot_cars.end()) {
                p = {spot->second.x,0.f,spot->second.y};
                yaw = spot->second.z;
            }
            if (const char* at = std::getenv("VIBE_TEST_JEEP_AT"); at && jeep_all_[i] == jeep_)      // "<x>,<z>[,<yaw>]": somewhere else (tests)
            {
                float s = 0.0f; glm::vec3 tp; glm::vec2 td;
                if (std::sscanf(at, "road,%f", &s) == 1 && highway::point_along(s, tp, td)) {      // "road,<metres>": on the course, in its right-hand lane, facing along it (tests)
                    const glm::vec2 lane = glm::vec2(tp.x, tp.z) + glm::vec2(-td.y, td.x) * 1.8f;
                    p = glm::vec3(lane.x, 0.0f, lane.y); yaw = std::atan2(-td.x, -td.y);
                } else std::sscanf(at, "%f,%f,%f", &p.x, &p.z, &yaw);
            }
            // VIBE_TEST_CAR_ROW=<x>,<z>,<yaw>[,<step>[,<first>[,<roll>]]]: parked cars in a row.
            // Optional roll in radians for inspecting the underside of parked cars.
            float row_roll=0.f;
            if (const char* row = std::getenv("VIBE_TEST_CAR_ROW")) {
                float rx = 0.0f, rz = 0.0f, ry = 0.0f, step = 4.5f, roll=0.f; int first = 8;
                // (VIBE_TEST_CAR_PICK=<i>,<j>,...: only these cars, in this order, make the row - three kinds side by side for a picture)
                int slot = int(i) - first;
                if (static const char* pk = std::getenv("VIBE_TEST_CAR_PICK"); pk) {
                    slot = -1; int n = 0;
                    for (const char* c = pk; *c; ++n) { if (std::atoi(c) == int(i)) { slot = n; break; } while (*c && *c != ',') ++c; if (*c == ',') ++c; }
                    first = 0;
                }
                if (std::sscanf(row, "%f,%f,%f,%f,%d,%f", &rx, &rz, &ry, &step, &first,&roll) >= 3 && slot >= 0 && (std::getenv("VIBE_TEST_CAR_PICK") || int(i) >= first)) {
                    row_roll=roll;
                    const float k = step * float(std::getenv("VIBE_TEST_CAR_PICK") ? slot : int(i) - first);
                    p = glm::vec3(rx + std::cos(ry) * k, 0.0f, rz - std::sin(ry) * k); yaw = ry;      // (along the cars' right)
                }
            }
            p.y = world_ground_height(p.x, p.z, rt_.water_level, 9);
            for (const std::vector<collision::AABB>* set : { static_cast<const std::vector<collision::AABB>*>(&world_.aabbs), &pkg_colliders() }) for (const auto& a : *set)      // (a slab it stands on: the apron)
                if (p.x > a.min.x && p.x < a.max.x && p.z > a.min.z && p.z < a.max.z && a.max.y > p.y && a.max.y < p.y + 1.0f) p.y = a.max.y;
            car_settle(*jeep_all_[i], p, yaw);        // (on its four wheels: the bay may slope)
            if (row_roll!=0.f && jeep_all_[i]!=jeep_) {
                auto& car=*jeep_all_[i];
                auto& pose=car.st.body;
                pose=glm::rotate(pose,row_roll,glm::vec3(0,0,1));
                float lift=0.f;
                for (const auto& box:car.boxes) {
                    const glm::vec3 up(pose[0].y,pose[1].y,pose[2].y);
                    lift=std::max(lift,glm::dot(glm::abs(up),box.half_extents)-glm::dot(up,box.center));
                }
                pose[3].y+=lift;
                car.body_prev=pose;
                for (int w=0;w<4;++w) car.st.wheel[w]=glm::translate(pose,car.wheel_pos[w]);
                jeep_place(car,car.st,0.f);
            }
            if (static const bool lo = std::getenv("VIBE_LOG_OVERLAP") != nullptr; lo) log::infof("[overlap] player car %zu put in its bay at (%.1f, %.1f) at frame %d%s", i, p.x, p.z, int(frame_number_), vspace_free(p, -yaw, 2.6f, 1.1f) ? "" : " - NOT FREE");
        }
        });
        // Restore only after regular parking, so the complete fleet can veto an
        // overlap. Fall back to the saved on-foot pose when the site changed.
        if (!showcase::active && (!opts_.max_frames || std::getenv("VIBE_CFG")) && !(npc_ && npc_->replica())) {
            live_fleet();
            const auto saved=game::Resume::load(kSettingsPath);
            if (size_t(saved.slot)<jeep_all_.size()) {
                auto* car=jeep_all_[saved.slot];
                const glm::vec3 pos(saved.x,car_ground(saved.x,saved.z),saved.z);
                bool clear=car && car->loaded && !car->net_owner && !car->net_driven &&
                    game::Resume::key(car->dir)==saved.model && pos.y>rt_.water_level &&
                    std::abs(pos.y-saved.y)<2.5f && vspace_free(pos,-saved.yaw,2.6f,1.08f);
                for (auto* other:jeep_all_) if (clear && other && other!=car && other->posed) {
                    const auto delta=glm::vec3(other->st.body[3])-pos;
                    if (std::abs(delta.y)<2.7f && glm::length(glm::vec2(delta.x,delta.z))<4.8f) clear=false;
                }
                if (clear) {
                    car_settle(*car,pos,saved.yaw);
                    car->net_mine=true;
                    car->access=car_access::Mode::Open;
                    car->driving=false;
                    car->resume_delay=saved.driving ? .6f : 0.f;
                    car->cam_init=false;
                    jeep_=car;
                    log::infof("[resume] restored car %d at %.1f %.1f, driving %d",saved.slot,pos.x,pos.z,int(saved.driving));
                } else log::infof("[resume] car %d unavailable or space occupied, continuing on foot",saved.slot);
            }
        }
    }
    // Put the previous car back in its bay. Two shots use the same circuit,
    // so leaving the first car at its last mark would obstruct the second one.
    if (showcase::active == showcase::Drive) {
        static PhysicsWorld::VehicleState parked;
        const auto index = size_t(showcase::drives[showcase::leg()].car);
        if (index >= jeep_all_.size() || !jeep_all_[index]->posed) return;
        if (jeep_ != jeep_all_[index]) {
            if (jeep_->driving) {
                jeep_->driving = jeep_->was_driving = false;
                jeep_->st = parked;
                jeep_->body_prev = parked.body;
                jeep_place(*jeep_, parked, 0.f);
            }
            jeep_ = jeep_all_[index];
            jeep_->cam_init = false;
        }
        if (!jeep_->driving && state_ == State::Playing && frame_number_ > 90) {
            parked = jeep_->st;
            jeep_->driving = jeep_->was_driving = true;
        }
        return;
    }
    // The parking pass may have selected a different car.
    JeepState& J = *jeep_;
    if (!J.driving || J.net_owner || car_entry_busy() || !globe::current().home)
        cars_x_->garage_visit={};
    // A PARKED CAR STANDS ON THE FLOOR THAT CAME AFTER IT (2026-12-12, the owner: "tow car parked inside road"). The
    // tow yard's own recovery truck was put at start-up, before the yard's package had streamed in: its gravel floor
    // (the sidecar's `pad`, 0.45 m over the land sunk under it) was in no ground list yet, so car_ground gave the
    // land and the truck stood 0.45 m in the yard's floor (his log: "[jeep] parked at (1521.5, 52.9, 2044.6)", the pad
    // at 53.35). The same for any players' car stood while nobody was near its place (a towed car put in a yard bay
    // unseen). Whenever the paved pads change, every players' car that stands still here is laid on its ground again
    // - only ever LIFTED (a car is never let down through a floor that went out of reach). Not one another machine
    // owns (its state comes from there), not the driven or simulated one, not one sliding.
    if (static uint64_t pads_seen = ~0ull; pkg_lists_gen() * 65536u + drive_pads_.size() != pads_seen) {
        pads_seen = pkg_lists_gen() * 65536u + drive_pads_.size();
        for (size_t i = 0; i < jeep_all_.size(); ++i) {
            JeepState& C = *jeep_all_[i];
            if (!C.loaded || !C.posed || C.driving || C.net_driven || (net_ && !C.net_mine) || (&C == jeep_ && C.spawned)) continue;
            if (glm::length(C.st.velocity) > 0.05f || (cars_x_ && cars_x_->shove.count(&C) && glm::length(C.st.velocity) > 0.0f)) continue;
            const glm::vec3 at(C.st.body[3]);
            const float yaw = std::atan2(C.st.body[2].x, C.st.body[2].z);      // (glm::rotate(yaw, y) turns +z to (sin yaw, 0, cos yaw))
            const float y = car_on_ground(C, at, yaw)[3].y;
            if (y < at.y + 0.05f || y > at.y + 2.0f) continue;      // (not under its floor; more than 2 m: a deck overhead, not its floor)
            car_settle(C, glm::vec3(at.x, y, at.z), yaw);
            log::infof("[jeep] parked car %zu (%s) at (%.1f, %.1f) lifted %.2f m onto the floor that streamed in after it was put there", i, C.dir.c_str(), double(at.x), double(at.z), double(y - at.y));
        }
    }
    { CPU_SCOPE("+jeep-cars"); cars_collide(dt); }                       // (the other cars are solid to this one, and what is struck moves: CARS STRIKE CARS, below)
    if (!J.spawned) { if (J.net_owner) return; { CPU_SCOPE("+jeep-spawn"); jeep_spawn(); } if (!J.spawned) return; }      // (another player's machine simulates it: jeep_net_receive)
    if (!globe::current().home) return;                    // (another part of the planet: it waits where it was left)
    { CPU_SCOPE("+jeep-feed"); jeep_feed_world(); }
    if (state_ != State::Playing) return;
    // Start with the parking brake set, like an ordinary parked spawn. Let
    // the suspension and ground contacts settle before enabling driver inputs.
    if (J.resume_delay>0.f && dt>0.f) {
        J.resume_delay=std::max(0.f,J.resume_delay-std::min(dt,.05f));
        if (!J.resume_delay && !J.driving && !J.net_owner && !J.net_driven && !pilot_flying() &&
            glm::distance(player_.position,glm::vec3(J.st.body[3]))<8.f &&
            J.st.body[1].y>.78f && glm::length(J.st.velocity)<1.5f) {
            J.driving=J.net_mine=true;
            J.cam_init=false;
            fly_mode_=false;
            log::infof("[resume] driver seated after suspension settled");
        }
    }
    if (!J.driving) {
        driving_wheel::release();
        // VIBE_TEST_JEEP=<throttle>[,<steer>]: drives itself (tests).
        static const char* test = std::getenv("VIBE_TEST_JEEP");
        if (test) {
            float th = 0.0f, stv = 0.0f; std::sscanf(test, "%f,%f", &th, &stv);
            if (frame_number_ > 90 && !g_test_left) { J.driving = true; J.net_mine = true; J.cam_init = false; }      // (not again after VIBE_TEST_KEYS X)
            (void)th; (void)stv;
        }
        J.burnout = false; physics_->vehicle_burnout(false);
        physics_->vehicle_input(0.0f, 0.0f, 0.0f, 1.0f);
        { CPU_SCOPE("+jeep-prefetch"); JeepState::prefetch_patch(*this); }      // (the next car's first ground patch, while the player walks to it)
        return;
    }
    {   // L: the head lights. The middle mouse button: the view nearer / farther.
        GLFWwindow* w = window_->handle();
        const bool l = glfwGetKey(w, GLFW_KEY_L) == GLFW_PRESS || in.car.lights;      // (the controller: the driver's table, game/pad_map.h)
        if (l && !J.prev_l) J.lights_on = !J.lights_on;
        if (static const bool tl = std::getenv("VIBE_TEST_JEEP_LIGHTS") != nullptr; tl) J.lights_on = true;      // (tests: the head lights on)
        if (static const char* ts = std::getenv("VIBE_TEST_CAR_SNOW"); ts && frame_number_ < 100) J.snow = float(std::atof(ts));     // (tests: the share of its snow the driven car starts with)
        J.prev_l = l;
        car_work_tick(J, dt, true, in.vehicle_key);      // (the vehicle function key - G: an ambulance's siren, a tipper's body)
        // (Dusk: a car that is driven puts its lights on by itself - once; after that L is the driver's.)
        if (cars_need_lights()) { if (!J.dusk_lit) { J.dusk_lit = true; J.lights_on = true; } }
        else { if (J.dusk_lit) J.lights_on = false; J.dusk_lit = false; }      // (and off again by itself at dawn: 2026-11-27, lights put on in the dusk burned all day)
        const bool mm = glfwGetMouseButton(w, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS || in.car.camera;
        if (mm && !J.prev_mm) J.cam_mode = (J.cam_mode + 1) % 4;      // (near, medium, far, from the driver's seat)
        if (static const char* tv = std::getenv("VIBE_TEST_JEEP_VIEW"); tv) {       // (tests: which view; "<s>:<view>,<s>:<view>,...": by the seconds at the wheel - carsnd 2026-12-12)
            if (!std::strchr(tv, ':')) J.cam_mode = std::clamp(std::atoi(tv), 0, 3);
            else {
                static float tvt = 0.0f; tvt += dt;
                float s = 0.0f; int v = 0, n = 0;
                for (const char* q = tv; std::sscanf(q, "%f:%d%n", &s, &v, &n) == 2; q += n, q += (*q == ',') ? 1 : 0) if (tvt >= s) J.cam_mode = std::clamp(v, 0, 3);
            }
        }
        J.prev_mm = mm;
    }
    float throttle = (in.fwd ? 1.0f : 0.0f) - (in.back ? 1.0f : 0.0f);
    const auto steering=car_response::driver_axis(float(in.right)-float(in.left),in.move_x,in.car.steer);
    float steer_in=steering.value;
    if (std::abs(in.move_y) > 0.05f) throttle = glm::clamp(in.move_y, -1.0f, 1.0f);
    float hand = in.jump ? 1.0f : 0.0f;
    if (static const char* test = std::getenv("VIBE_TEST_JEEP"); test) {
        hand = 0.0f;
        std::sscanf(test, "%f,%f,%f", &throttle, &steer_in, &hand);      // (a third number: the hand brake - 1 holds a car parked on a slope)
        // (steer 9: it follows the course by itself, in the right-hand lane, at up to <throttle> x 30 m/s)
        if (steer_in > 5.0f) {
            const glm::vec3 p(J.st.body[3]);
            const glm::vec3 f0 = -glm::vec3(J.st.body[2]);
            const float sp = glm::length(J.st.velocity);
            float d = 0.0f, h = 0.0f, s = 0.0f;
            steer_in = 0.0f;
            // VIBE_TEST_DRIVE=<lane>|tower|home (with VIBE_TEST_JEEP=<t>,9): the car is put at the start of a
            // commuters' route through that lane (npc::World::commute_route: R1 .. R4, turn-out, base-mouth-in ...;
            // "tower": the first home to the car park, "home": back) and drives it as they plan it - at the
            // route's own speeds, at most <t> x 30 m/s. The log ([drive]) says every second how far it is off the
            // route and how high its body is over the route's surface, and at the end the worst of each.
            // (several routes one after another: "R1+R2+R3+R4" - the car is put at the start of each in turn)
            // ("hill": the hill track from the castle lane over its bridge up to the saddle - highway.cpp build_hill_track - at 8 m/s)
            // ("line:<line>:<from>:<to>[:<m/s>]": a stretch of a road line, no traffic needed - line_route; VIBE_NO_NPC=1 then keeps the road clear)
            static const char* drv_all = std::getenv("VIBE_TEST_DRIVE");
            static std::string drv_list = drv_all ? drv_all : "", drv_name;
            static const char* drv = drv_all ? drv_name.c_str() : nullptr;
            static std::vector<glm::vec4> route; static bool placed = false, done = false; static size_t ri = 0;
            static float worst_off = 0.0f, dy_min = 1e9f, dy_max = -1e9f;
            static float jolt = 0.0f, vy_prev = 0.0f; static glm::vec3 jolt_at(0.0f);      // (the worst change of the body's vertical speed from one frame to the next: a bump)
            static const bool lines_only = (drv_list.rfind("line:",0)==0 || drv_list.rfind("road:bruna",0)==0) &&
                drv_list.find("+R")==std::string::npos && drv_list.find("+h")==std::string::npos;
            if (drv_all && (npc_ || lines_only) && route.empty() && !done) {
                if (drv_list.empty()) done = true;
                else {
                    const size_t plus = drv_list.find('+');
                    drv_name = drv_list.substr(0, plus); drv_list = plus == std::string::npos ? std::string() : drv_list.substr(plus + 1);
                    drv = drv_name.c_str(); placed = false; ri = 0; worst_off = 0.0f; dy_min = 1e9f; dy_max = -1e9f; jolt = 0.0f; vy_prev = 0.0f;
                }
            }
            if (drv_all && (npc_ || lines_only) && route.empty() && !done) {
                if (!(std::string(drv) == "hill" && hill_route(route)) && !line_route(drv_name, route) && !road_route(drv_name, route) && !dirt_route(drv_name, route) && (!npc_ || !npc_->commute_route(drv, route) || route.size() < 4)) { log::warnf("[drive] no route through %s", drv); done = true; route.clear(); }
            }
            if (drv && !route.empty() && !placed) {
                const glm::vec2 t = glm::normalize(glm::vec2(route[3].x - route[0].x, route[3].z - route[0].z));
                physics_->vehicle_teleport(glm::vec3(route[0]) + glm::vec3(0.0f, 0.6f, 0.0f), std::atan2(-t.x, -t.y));
                placed = true;
                float len = 0.0f; for (size_t i = 1; i < route.size(); ++i) len += glm::distance(glm::vec3(route[i]), glm::vec3(route[i - 1]));
                log::infof("[drive] the route through %s: %zu points, %.0f m, from (%.1f, %.1f, %.1f)", drv, route.size(), double(len), route[0].x, route[0].y, route[0].z);
            } else if (drv && !route.empty() && placed) {
                // (the route's point nearest the car, never back)
                for (size_t k = ri, e = std::min(route.size(), ri + 40); k < e; ++k)
                    if (glm::distance(glm::vec2(route[k].x, route[k].z), glm::vec2(p.x, p.z)) < glm::distance(glm::vec2(route[ri].x, route[ri].z), glm::vec2(p.x, p.z))) ri = k;
                const float off = glm::distance(glm::vec2(route[ri].x, route[ri].z), glm::vec2(p.x, p.z));
                const float dy = p.y - route[ri].y;
                // ([jx 2026-12-11] put far from where the player stood, the car fell through ground that was not loaded
                //  yet - and fell for the rest of the run. Under its route by 25 m: put back on it, as often as it takes.)
                if (dy < -25.0f) {
                    const size_t a = std::min(ri, route.size() - 4);
                    const glm::vec2 t = glm::normalize(glm::vec2(route[a + 3].x - route[a].x, route[a + 3].z - route[a].z));
                    physics_->vehicle_teleport(glm::vec3(route[a]) + glm::vec3(0.0f, 0.6f, 0.0f), std::atan2(-t.x, -t.y));
                    log::warnf("[drive] %s: the car fell %.0f m under its route at point %zu (the ground was not there yet) - put back on it", drv, double(-dy), a);
                    return;
                }
                if (ri > 2 && ri + 4 < route.size() && std::abs(J.st.velocity.y - vy_prev) > jolt) { jolt = std::abs(J.st.velocity.y - vy_prev); jolt_at = p; }
                vy_prev = J.st.velocity.y;
                // ([roads 2026-12-05] what stands in the way: rays forward from the bumper's height and the wheel's, 3 m;
                //  a face that is no floor is logged - where, which way it looks, how high over the route - once a second)
                {
                    static int next_wall = 0;
                    const glm::vec3 fw = glm::normalize(glm::vec3(f0.x, 0.0f, f0.z));
                    for (float up : { 0.35f, 0.7f }) {
                        if (frame_number_ < next_wall) break;
                        const PhysicsWorld::RayHit rh = physics_->raycast_static(p + fw * 1.8f + glm::vec3(0.0f, up - 0.4f, 0.0f), fw, 3.0f);
                        if (rh.hit && std::abs(rh.normal.y) < 0.6f) {
                            log::infof("[drive] a wall ahead: at (%.2f, %.2f, %.2f), %.1f m off, looking (%.2f, %.2f, %.2f), %.2f m over the route's surface, %.1f m/s",
                                       double(rh.position.x), double(rh.position.y), double(rh.position.z), double(rh.distance), double(rh.normal.x), double(rh.normal.y), double(rh.normal.z),
                                       double(rh.position.y - route[ri].y), double(sp));
                            next_wall = int(frame_number_) + 60;
                        }
                    }
                }
                if (frame_number_ % 6 == 0 && ri > 2 && ri + 4 < route.size()) { worst_off = std::max(worst_off, off); dy_min = std::min(dy_min, dy); dy_max = std::max(dy_max, dy); }
                const size_t look = std::min(route.size() - 1, ri + size_t(1.5f + (5.0f + sp * 0.4f) / 3.0f));      // (a short look: on a ramp 4.6 m wide a long one cuts the bends)
                const glm::vec2 f2 = glm::normalize(glm::vec2(f0.x, f0.z));
                const glm::vec2 to = glm::normalize(glm::vec2(route[look].x - p.x, route[look].z - p.z) + glm::vec2(1e-6f, 0.0f));
                steer_in = glm::clamp(std::atan2(f2.x * to.y - f2.y * to.x, glm::dot(f2, to)) * 2.5f, -1.0f, 1.0f);
                float top = throttle * 30.0f;
                for (size_t k = ri; k < std::min(route.size(), ri + 30); ++k) top = std::min(top, std::sqrt(route[k].w * route[k].w + 2.0f * 2.5f * 3.0f * float(k - ri)));
                top = std::min(top, std::sqrt(2.0f * 2.5f * std::max(3.0f * float(route.size() - 1 - ri) - 4.0f, 0.0f)));      // (to a stop at its end)
                const bool end = ri + 3 >= route.size();
                if (end) top = 0.0f;
                const bool pass=drv_name.rfind("road:bruna",0)==0;
                if (end && pass && sp<3.f) { hand=1.f; steer_in=0.f; } // hold on the downhill grade
                throttle = sp < top ? 1.0f : (sp > top + 1.5f ? -0.6f : 0.0f);
                if (frame_number_ % 60 == 0)
                    log::infof("[drive] at (%.1f, %.1f, %.1f) point %zu of %zu, %.2f m off the route, body %.2f m over its surface, %.1f m/s, on line %d", p.x, p.y, p.z, ri, route.size(), double(off), double(dy), double(sp), highway::on_line(p.x, p.z, p.y));
                // ([marks 2026-12-05] the last of the routes on a dirt road (dirt_route): the car stays standing at its end - the ruts behind it are looked at)
                static bool held = false;
                if (end && sp < 0.5f && !done && !held) {
                    std::vector<glm::vec4> tmp;
                    if (drv_list.empty() && (pass || dirt_route(drv_name, tmp))) held = true;
                    else route.clear();          // (the next one, if there is one)
                    log::infof("[drive] done with %s: the worst %.2f m off the route; the body %.2f .. %.2f m over its surface; the worst jolt %.2f m/s in a frame at (%.1f, %.1f, %.1f)", drv, double(worst_off), double(dy_min), double(dy_max), double(jolt), double(jolt_at.x), double(jolt_at.y), double(jolt_at.z));
                }
            } else
            if (highway::nearest(p.x, p.z, 300.0f, d, h, s)) {
                glm::vec3 tp; glm::vec2 td;
                const glm::vec2 f2 = glm::normalize(glm::vec2(f0.x, f0.z));
                // (the way round it already faces)
                static float way = 0.0f;
                if (way == 0.0f && highway::point_along(s, tp, td)) way = glm::dot(td, f2) >= 0.0f ? 1.0f : -1.0f;
                if (highway::point_along(s + way * (12.0f + sp * 0.9f), tp, td)) {
                    td *= way;
                    const glm::vec2 lane = glm::vec2(tp.x, tp.z) + glm::vec2(-td.y, td.x) * 1.8f;
                    const glm::vec2 to = glm::normalize(lane - glm::vec2(p.x, p.z));
                    steer_in = glm::clamp((f2.x * to.y - f2.y * to.x) * 3.0f, -1.0f, 1.0f);
                }
            }
            if (!(drv && placed && !route.empty())) {      // (VIBE_TEST_DRIVE has set its own)
                float top = throttle * 30.0f;
                // VIBE_TEST_JEEP_STEPS="<km/h>:<s>,<km/h>:<s>,...": the speed held in steps, one after the other
                // (the last is kept) - e.g. "0:8,50:12,100:16" for the sound mix at idle, 50 and 100 km/h.
                if (static const char* st = std::getenv("VIBE_TEST_JEEP_STEPS"); st) {
                    static float t_steps = 0.0f; static int last_step = -1;
                    t_steps += dt;
                    float acc = 0.0f, kmh = 0.0f, secs = 0.0f; int idx = 0, n = 0;
                    for (const char* q = st; *q && std::sscanf(q, "%f:%f%n", &kmh, &secs, &n) == 2; q += n, q += (*q == ',') ? 1 : 0, ++idx) {
                        top = kmh / 3.6f;
                        if (t_steps < (acc += secs)) break;
                    }
                    if (idx != last_step) { last_step = idx; log::infof("[sound-mix] step %d: %.0f km/h held (now %.0f km/h)", idx, double(top * 3.6f), double(sp * 3.6f)); }
                }
                throttle = sp < top ? 1.0f : (sp > top + 2.0f ? -0.3f : 0.0f);
            }
        }
    }

    // VIBE_TEST_KEYS="<s>:<keys>;<s>:<keys>;...": THE PLAYER'S OWN KEYS, by the clock (seconds at the wheel; with
    // VIBE_TEST_JEEP=0,0, which puts the driver in). From each <s> on the keys named are held: W throttle, S brake /
    // reverse, A left, D right, H the handbrake (space), B the boost (shift); "-" none. They are turned into the
    // pedal, the wheel and the handbrake exactly as the keyboard's are (the lines above), so everything that stands
    // between a key and the car - the eased throttle, traction control, the steering's limit - is in the way as it
    // is for a player. What a test shows with this is what a player gets. The log says twice a second what the car does.
    if (static const char* tk = std::getenv("VIBE_TEST_KEYS"); tk) {      // VIBE_TEST_KEYS="<s>:<keys>;...": the player's own keys by the clock (W S A D, H handbrake, B boost), through the keyboard's own path
        static float tt = 0.0f, lt = 0.0f;
        tt += dt;
        const char* now = "-";
        for (const char* q = tk; q && *q;) {
            const float s = float(std::atof(q));
            const char* c = std::strchr(q, ':');
            if (!c) break;
            if (tt >= s) now = c + 1;
            q = std::strchr(c, ';');
            if (q) ++q;
        }
        bool kw = false, ks = false, ka = false, kd = false, kh = false, kb = false;
        bool kx = false;
        for (const char* q = now; *q && *q != ';'; ++q) {
            kw |= *q == 'W'; ks |= *q == 'S'; ka |= *q == 'A'; kd |= *q == 'D'; kh |= *q == 'H'; kb |= *q == 'B'; kx |= *q == 'X';
            if (*q >= '0' && *q <= '3') J.cam_mode = *q - '0';      // ([carsnd 2026-12-12] a digit: that view - 3 the driver's seat, 0..2 the chase views)
        }
        if (kx) { g_test_left = true; jeep_use(true); return; }      // ([carsnd] X: out of the car at once - its engine runs down)
        throttle = (kw ? 1.0f : 0.0f) - (ks ? 1.0f : 0.0f);
        steer_in = (kd ? 1.0f : 0.0f) - (ka ? 1.0f : 0.0f);
        hand = kh ? 1.0f : 0.0f;
        in.sprint = kb;
        if (tt - lt >= 0.5f) {
            lt = tt;
            const glm::vec3 f0 = -glm::vec3(J.st.body[2]);
            const float vf = glm::dot(J.st.velocity, f0);
            log::infof("[keys] %.1f s: keys %.*s -> %.0f km/h (%.1f m/s forwards, %.1f sideways), gear %d, %.0f rpm, rear tread %.1f / %.1f m/s, front %.1f / %.1f, slip %.2f %.2f %.2f %.2f, burnout %d, eased to %.2f",
                       double(tt), int(std::strcspn(now, ";")), now, double(glm::length(J.st.velocity) * 3.6f), double(vf), double(glm::dot(J.st.velocity, glm::normalize(glm::vec3(J.st.body[0])))), J.st.gear, double(J.st.rpm),
                       double(J.st.wheel_spin[2] * J.wheel_radius), double(J.st.wheel_spin[3] * J.wheel_radius), double(J.st.wheel_spin[0] * J.wheel_radius), double(J.st.wheel_spin[1] * J.wheel_radius),
                       double(J.st.wheel_slip[0]), double(J.st.wheel_slip[1]), double(J.st.wheel_slip[2]), double(J.st.wheel_slip[3]), J.burnout ? 1 : 0, double(J.tc));
        }
    }
    // VIBE_TEST_JEEP_LIFT=<s>: after <s> seconds at the wheel, the foot off the throttle (tests: the change up on lifting off).
    if (static const char* lf = std::getenv("VIBE_TEST_JEEP_LIFT"); lf) {
        if (!std::getenv("VIBE_TEST_JEEP_SKID") && !std::getenv("VIBE_TEST_JEEP_TURN")) J.test_t += dt;
        if (J.test_t > float(std::atof(lf))) throttle = 0.0f;
    }
    // VIBE_TEST_JEEP_SKID=<s>: after <s> seconds at the wheel, full lock and the handbrake (tests).
    if (static const char* sk = std::getenv("VIBE_TEST_JEEP_SKID"); sk) {
        J.test_t += dt;
        if (J.test_t > float(std::atof(sk))) { hand = 1.0f; steer_in = 1.0f; throttle = 0.0f; }
    }
    // VIBE_TEST_JEEP_TURN=<s>: after <s> seconds at the wheel, full lock, the throttle held (tests: how hard it corners).
    if (static const char* tn = std::getenv("VIBE_TEST_JEEP_TURN"); tn) {
        if (!std::getenv("VIBE_TEST_JEEP_SKID")) J.test_t += dt;
        if (J.test_t > float(std::atof(tn))) {
            steer_in = 1.0f; throttle = 0.6f;
            if (frame_number_ % 12 == 0)
                log::infof("[jeep] turn: %.0f km/h, %.2f g across, steer %.2f", double(glm::length(J.st.velocity) * 3.6f),
                           double(glm::length(glm::cross(J.st.angular_velocity, J.st.velocity)) / 9.81f), double(J.steer));
        }
    }
    // VIBE_TEST_JEEP_PERF=1: how the car goes, as numbers (tests; with VIBE_TEST_JEEP_AT on a long
    // straight). From rest: full throttle straight on until 100 km/h ("0-100 in"); then held at
    // 60 km/h for two seconds; then full lock with the throttle held for four seconds (the most
    // sideways g, the body's most roll); then the brakes to a stop (100-0 is not measured: from 60).
    vibe::fn_part([&] {
    if (static const bool perf = std::getenv("VIBE_TEST_JEEP_PERF") != nullptr; perf) {
        static int phase = 0; static float t = 0.0f, g_max = 0.0f, roll_max = 0.0f, g_lat = 0.0f, g_sum = 0.0f, g_n = 0.0f; static glm::vec3 v_was(0.0f);
        {   // (the sideways acceleration: the change of the velocity across the car, smoothed over a fifth of a second)
            const glm::vec3 a = dt > 0.0f ? (J.st.velocity - v_was) / dt : glm::vec3(0.0f);
            v_was = J.st.velocity;
            const glm::vec3 rgt = glm::normalize(glm::vec3(J.st.body[0]));
            g_lat += (std::abs(glm::dot(a, rgt)) / 9.81f - g_lat) * std::min(1.0f, dt / 0.2f);
        }
        const float sp = glm::length(J.st.velocity);
        t += dt; hand = 0.0f;
        {   // (along the road, in its right-hand lane, as the autopilot of VIBE_TEST_JEEP=<t>,9 steers: it stays on asphalt)
            steer_in = 0.0f;
            glm::vec2 f2(-J.st.body[2].x, -J.st.body[2].z);
            f2 = glm::length(f2) > 1e-3f ? glm::normalize(f2) : glm::vec2(0.0f, -1.0f);
            // (VIBE_TEST_JEEP_PERF=2: on open ground - straight on the way it faced at the start, and a steady
            //  full lock to the right in the third part instead of left and right)
            static const int pmode = std::atoi(std::getenv("VIBE_TEST_JEEP_PERF"));
            static glm::vec2 h0(0.0f);
            if (h0 == glm::vec2(0.0f)) h0 = f2;
            if (pmode == 2) steer_in = glm::clamp((f2.x * h0.y - f2.y * h0.x) * 4.0f, -1.0f, 1.0f);
            else {
            const glm::vec3 p(J.st.body[3]);
            float d = 0.0f, h = 0.0f, s = 0.0f;
            static float way = 0.0f;
            glm::vec3 tp; glm::vec2 td;
            if (highway::nearest(p.x, p.z, 300.0f, d, h, s)) {
                if (way == 0.0f && highway::point_along(s, tp, td)) way = glm::dot(td, f2) >= 0.0f ? 1.0f : -1.0f;
                if (highway::point_along(s + way * (12.0f + sp * 0.9f), tp, td)) {
                    td *= way;
                    const glm::vec2 to = glm::normalize(glm::vec2(tp.x, tp.z) + glm::vec2(-td.y, td.x) * 1.8f - glm::vec2(p.x, p.z));
                    steer_in = glm::clamp((f2.x * to.y - f2.y * to.x) * 3.0f, -1.0f, 1.0f);
                }
            }
            }
        }
        if (phase == 0 && std::atoi(std::getenv("VIBE_TEST_JEEP_PERF")) == 2 && sp * 3.6f >= 60.0f) { phase = 1; t = 3.0f; }      // (on open ground: only up to 60, and a second there - the room is the apron's)
        if (phase == 0) { throttle = 1.0f; if (sp * 3.6f >= 100.0f) { log::infof("[jeep] perf: %s 0-100 km/h in %.2f s", J.dir.c_str(), double(t)); phase = 1; t = 0.0f; } else if (t > 30.0f) { log::infof("[jeep] perf: %s 0-100 not reached in 30 s (%.0f km/h)", J.dir.c_str(), double(sp * 3.6f)); phase = 1; t = 0.0f; } }
        else if (phase == 1) { throttle = sp * 3.6f > 62.0f ? -0.6f : (sp * 3.6f < 58.0f ? 0.7f : 0.25f); if (t > 4.0f) { phase = 2; t = 0.0f; } }
        else if (phase == 2) {
            steer_in = (std::atoi(std::getenv("VIBE_TEST_JEEP_PERF")) == 2 || std::fmod(t, 2.4f) < 1.2f) ? 1.0f : -1.0f; throttle = 0.45f;      // (full lock one way, then the other, 1.2 s each: it stays on the road)
            if (t > 0.8f) {
                g_max = std::max(g_max, g_lat); if (t > 2.0f) { g_sum += g_lat; g_n += 1.0f; }
                roll_max = std::max(roll_max, std::abs(std::asin(glm::clamp(J.st.body[0].y, -1.0f, 1.0f))));
            }
            if (t > 4.8f) { log::infof("[jeep] perf: %s full lock %s from 60 km/h: up to %.2f g sideways (%.2f g on average over the last 2.8 s), body roll up to %.1f deg, %.0f km/h at the end", J.dir.c_str(), std::atoi(std::getenv("VIBE_TEST_JEEP_PERF")) == 2 ? "to the right" : "left and right", double(g_max), double(g_sum / std::max(g_n, 1.0f)), double(glm::degrees(roll_max)), double(sp * 3.6f)); phase = 3; t = 0.0f; }
        } else { throttle = sp > 0.5f ? -1.0f : 0.0f; }
    }
    });
    // VIBE_TEST_JEEP_RUN=<seconds>[,<pedal>[,<steer>]]: from rest, the pedal (1) held for so long, straight on (or the
    // steering given); the log says twice a second for the first 8 s, then every 2.5 s: the speed, the engine, the
    // gear, how much faster than the road the driven tyres run (m/s) and their slip ratio, the throttle the
    // traction control leaves, the slope under the car; and at the end 0-100 km/h, the top speed, the distance, the
    // height gained. With VIBE_TEST_JEEP (which puts the driver in) and VIBE_TEST_JEEP_AT.
    vibe::fn_part([&] {
    if (static const char* rn = std::getenv("VIBE_TEST_JEEP_RUN"); rn) {
        static float secs = 30.0f, ped = 1.0f, str = 99.0f; static bool parsed = false;
        if (!parsed) { parsed = true; std::sscanf(rn, "%f,%f,%f", &secs, &ped, &str); }
        static float t = 0.0f, next = 0.0f, v_top = 0.0f, t100 = -1.0f, slip_max = 0.0f, y0 = 0.0f, pitch_max = 0.0f; static glm::vec3 p0(0.0f); static bool done = false, begun = false;
        const float sp = glm::length(J.st.velocity);
        const float vf = glm::dot(J.st.velocity, -glm::vec3(J.st.body[2]));
        if (!begun) { begun = true; p0 = glm::vec3(J.st.body[3]); y0 = p0.y; }
        t += dt; hand = 0.0f;
        if (!done) {
            throttle = ped; if (str < 9.0f) steer_in = str;      // (no steering given: whatever VIBE_TEST_JEEP steers - 9 follows the course)
            v_top = std::max(v_top, sp);
            const bool front = J.tune.front_drive > 0.5f;
            float ss = 0.0f;
            for (int w = front ? 0 : 2; w < (front ? 2 : 4); ++w) ss = std::max(ss, std::abs(J.st.wheel_spin[w]) * J.wheel_radius - std::abs(vf));
            const float ratio = ss / std::max(std::abs(vf), 1.0f);
            if (t > 0.3f) slip_max = std::max(slip_max, ratio);
            const float pitch = glm::degrees(std::asin(glm::clamp(-J.st.body[2].y, -1.0f, 1.0f)));
            pitch_max = std::max(pitch_max, pitch);
            if (t100 < 0.0f && sp * 3.6f >= 100.0f) { t100 = t; log::infof("[run] %s: 0-100 km/h in %.2f s", J.dir.c_str(), double(t)); }
            if (t >= next) {
                next += t < 8.0f ? 0.5f : 2.5f;
                log::infof("[run] %s %5.1f s: %6.1f km/h, %4.0f rpm, gear %d, driven tyres %+.1f m/s past the road (slip ratio %.2f), throttle left %.2f, nose up %.1f deg, wheels down %d%d%d%d", J.dir.c_str(), double(t), double(vf * 3.6f),
                           double(J.st.rpm), J.st.gear, double(ss), double(ratio), double(J.tc), double(pitch), int(J.st.wheel_contact[0]), int(J.st.wheel_contact[1]), int(J.st.wheel_contact[2]), int(J.st.wheel_contact[3]));
            }
            if (t > secs) {
                done = true;
                const glm::vec3 p1(J.st.body[3]);
                log::infof("[run] %s: 0-100 km/h %s, top speed %.0f km/h, %.0f m driven, %.1f m climbed, steepest nose-up %.1f deg, most slip ratio after the first 0.3 s %.2f", J.dir.c_str(),
                           t100 > 0.0f ? (std::to_string(t100).substr(0, 5) + " s").c_str() : "not reached", double(v_top * 3.6f), double(glm::distance(glm::vec2(p0.x, p0.z), glm::vec2(p1.x, p1.z))), double(p1.y - y0), double(pitch_max), double(slip_max));
            }
        } else throttle = sp > 0.5f ? -1.0f : 0.0f;
    }
    });
    // VIBE_TEST_JEEP_FLIP=<s>: after <s> seconds at the wheel the car is thrown over - a blow up
    // under its left side (tests: the chase view in a roll, VIBE_LOG_JEEP_CAM).
    if (static const char* fl = std::getenv("VIBE_TEST_JEEP_FLIP"); fl) {
        static float ft = 0.0f; static bool done = false;
        ft += dt;
        if (!done && ft > float(std::atof(fl))) {
            done = true;
            const glm::vec3 com(J.st.body * glm::vec4(0.0f, J.tune.com_height, 0.0f, 1.0f));
            physics_->vehicle_impulse(glm::vec3(0.0f, J.tune.mass * 6.5f, 0.0f), com - glm::normalize(glm::vec3(J.st.body[0])) * 0.9f);
            log::infof("[jeep] test: thrown over at %.0f km/h", double(glm::length(J.st.velocity) * 3.6f));
        }
    }
    const glm::vec3 fwd = -glm::vec3(J.st.body[2]);
    const float v_fwd

 = glm::dot(J.st.velocity, fwd), speed = glm::length(J.st.velocity);
    // A BURNOUT: the handbrake (space) and the throttle together from a standstill. The front
    // brakes hold the car, the rear wheels spin under full power - the engine screams, the rear
    // tyres smoke and squeal (jeep_marks, car_tyre_audio). Let go of the handbrake with the
    // throttle still down and it launches. Held until the handbrake is let go; at speed the
    // handbrake is the handbrake (a slide). VIBE_TEST_BURNOUT=<s0>,<s1>[,<steer>[,<hold>]]: held from s0 to s1
    // seconds at the wheel, the throttle down until <hold> (4) s after, the wheel at <steer> (-1..1; with a
    // long hold: round and round on the power) (tests).
    // VIBE_TEST_DONUT=<s0>,<s1>[,<steer>]: from s0 to s1 seconds at the wheel the throttle is down and the wheel at <steer>
    // (1: full lock), and nothing eases the throttle (as with the handbrake, but without its brakes): the car goes round
    // and round on the power, its rear tyres spinning (tests: a doughnut's smoke. A player's foot is eased - see
    // THE MUSCLE CAR'S RIGHT FOOT below - so this is a staged thing, not something the keys do).
    bool donut_now = false;
    if (static const char* td = std::getenv("VIBE_TEST_DONUT"); td) {
        static float s0 = 1.0f, s1 = 12.0f, st = 1.0f, tt = 0.0f; static bool rd = false;
        if (!rd) { rd = true; std::sscanf(td, "%f,%f,%f", &s0, &s1, &st); }
        tt += dt;
        donut_now = tt > s0 && tt < s1;
        hand = 0.0f; throttle = donut_now ? 1.0f : 0.0f; steer_in = donut_now ? st : 0.0f;
        if (static float lt = 0.0f; tt - lt > 0.5f && tt < s1 + 3.0f) {
            lt = tt;
            log::infof("[jeep] doughnut test %.1f s: %.1f km/h, %.0f rpm, gear %d, rear wheels %.1f / %.1f rad/s, heading %.0f deg", double(tt), double(speed * 3.6f), double(J.st.rpm), J.st.gear,
                       double(J.st.wheel_spin[2]), double(J.st.wheel_spin[3]), double(glm::degrees(std::atan2(fwd.x, -fwd.z))));
        }
    }
    // A DOUGHNUT ON THE KEYS (2026-12-04; the owner wants to SEE the tyre smoke in play, and a doughnut is what makes
    // most of it): the handbrake, the throttle AND the wheel hard over, from all but a standstill. Until now that was
    // a standing burnout with the wheels turned - the front brakes held the car and it did not go round. Now, with
    // the wheel over, the brakes are off and nothing eases the throttle (exactly what VIBE_TEST_DONUT stages): the
    // rear steps out and the car goes round on the power for as long as the three are held. Let the wheel go and it
    // is a burnout again (if it stands) or a slide. Nothing else of the handling is touched: the handbrake with the
    // throttle and the wheel straight is the burnout it was, the throttle alone is eased as it was.
    {
        static bool on = false;
        const bool keys = hand > 0.5f && throttle > 0.05f && std::abs(steer_in) > 0.5f;
        if (!keys) on = false;
        else if (!on && speed < 3.0f) on = true;
        if (on) { donut_now = true; hand = 0.0f; }
    }
    {
        static const char* tb = std::getenv("VIBE_TEST_BURNOUT");
        if (tb) {
            static float s0 = 1.0f, s1 = 4.0f, tt = 0.0f, st = 0.0f, hold = 4.0f; static bool rd = false;
            if (!rd) { rd = true; std::sscanf(tb, "%f,%f,%f,%f", &s0, &s1, &st, &hold); }
            tt += dt;
            hand = (tt > s0 && tt < s1) ? 1.0f : 0.0f; throttle = (tt > s0 && tt < s1 + hold) ? 1.0f : 0.0f; steer_in = st;
            if (static float lt = 0.0f; tt - lt > 0.5f && tt < s1 + 5.0f) {
                lt = tt;
                log::infof("[jeep] burnout test %.1f s: %s, %.1f km/h, %.0f rpm, gear %d, rear wheels %.1f / %.1f rad/s, front %.1f / %.1f, squeal %.2f, puffs %zu",
                           double(tt), J.burnout ? "burnout" : "-", double(speed * 3.6f), double(J.st.rpm), J.st.gear, double(J.st.wheel_spin[2]), double(J.st.wheel_spin[3]),
                           double(J.st.wheel_spin[0]), double(J.st.wheel_spin[1]), double(J.squeal), J.puffs.size());
            }
        }
        const bool want = hand > 0.5f && throttle > 0.05f;
        if (!want) J.burnout = false;
        else if (!J.burnout && std::abs(v_fwd) < 3.0f) J.burnout = true;
    }
    // VIBE_TEST_REVERSE=1 (with VIBE_TEST_JEEP): five seconds in reverse (from 12 s: the driver is in his seat by then), then full ahead; the log
    // says every tenth of a second how fast it goes, whether it brakes, and the gear.
    if (static const bool tr = std::getenv("VIBE_TEST_REVERSE") != nullptr; tr) {
        static float tt = 0.0f, lt = -1.0f;
        tt += dt;
        throttle = tt < 12.0f ? 0.0f : tt < 17.0f ? -1.0f : 1.0f; steer_in = 0.0f;
        if (tt > 12.0f && tt < 21.0f && tt - lt >= (tt > 16.9f && tt < 18.2f ? 0.0f : 0.25f)) {
            lt = tt;
            log::infof("[jeep] reverse test %.1f s: %+.2f m/s, brake %d, gear %d, %.0f rpm", double(tt), double(v_fwd), J.brake_in > 0.05f ? 1 : 0, J.st.gear, double(J.st.rpm));
        }
    }
    const auto wheel_input=driving_wheel::read(window_->handle(),physics_->vehicle_rack_torque(),dt);
    if (wheel_input.active) {
        steer_in=wheel_input.steer;
        if (wheel_input.gas>0) throttle=wheel_input.gas;
    }
    // Service the local car in place. The normal damage generation also
    // publishes the restored panels, wheels and glass to other players.
    if (!J.net_owner && !car_entry_busy()) {
        auto& visit=cars_x_->garage_visit;
        const auto* shop=places::home().find(garage::place);
        if (!shop) visit={};
        else {
            const auto offset=glm::vec3(J.st.body[3])-shop->at;
            if (visit.step(&J,offset,J.st.body[1].y,fwd.x,speed,throttle,dt)) {
                auto* damage=cdmg_ ? cdmg_->car(J,false) : nullptr;
                const auto before=damage ? damage->st.lost : 0u;
                const float health=car_engine_health(J);
                car_damage_reset(J);
                physics_->vehicle_service();
                physics_->vehicle_state(J.st);
                J.body_prev=J.st.body;
                log::infof("[garage] %s serviced, lost parts %x -> %x, engine %.2f -> %.2f",
                    J.dir.c_str(),unsigned(before),damage ? unsigned(damage->st.lost):0u,
                    double(health),double(car_engine_health(J)));
            }
            if (visit.phase==garage::Phase::Service) hand=1.f;
        }
    }
    float forward = throttle, brake = wheel_input.brake;
    // THE OTHER WAY: BRAKE TO A STOP, THEN GO (2026-12-02, the owner: "when reversing and then
    // accelerating I see brake lights flashing and accelerating is difficult. Only after a while").
    // Rolling back with the pedal down the car braked - but only down to 1.2 m/s, where the brake
    // was let go with the car still rolling back and the drive cut for the change of gear: its
    // speed then hung about that very 1.2 m/s, the brake coming on and off with every frame that
    // crossed it. Now it is one decision, held: the brake stays on until the car all but stands
    // (0.3 m/s), and under 2 m/s the box is already told which way it will go (a breath of
    // throttle that way: the automatic changes R <-> 1 on the sign), so the gear is in and the
    // clutch home by the time it stands. VIBE_OLD_REVERSE=1: as before.
    static const bool old_rev = std::getenv("VIBE_OLD_REVERSE") != nullptr;
    if (old_rev) {
        if (throttle < -0.05f && v_fwd > 1.2f) { brake = -throttle; forward = 0.0f; }
        else if (throttle > 0.05f && v_fwd < -1.2f) { brake = throttle; forward = 0.0f; }
    } else {
        if (throttle < -0.05f && v_fwd > 1.2f) J.dir_brake = -1;
        else if (throttle > 0.05f && v_fwd < -1.2f) J.dir_brake = 1;
        if (J.dir_brake > 0 && (throttle <= 0.05f || v_fwd > -0.3f)) J.dir_brake = 0;
        if (J.dir_brake < 0 && (throttle >= -0.05f || v_fwd < 0.3f)) J.dir_brake = 0;
        if (J.dir_brake != 0) {
            brake = std::abs(throttle);
            forward = std::abs(v_fwd) < 2.0f ? 0.02f * float(J.dir_brake) : 0.0f;
        }
    }
    // Speed and lateral slip limit the requested angle. Test scripts
    // and autopilots that replaced the axis retain the key ramp.
    const car_response::SteeringInput driver{steer_in,steering.analog && steer_in==steering.value};
    static const bool old_lock = std::getenv("VIBE_OLD_KEY_LOCK") != nullptr;
    const bool cage=physics_->vehicle_is_cage();
    const auto* axis=cage && !wheel_input.active && !old_lock && !g_car_tune_old ? &driver:nullptr;
    float applied_steer=0;
    if (wheel_input.active) {
        J.steer=applied_steer=wheel_input.steer;
    } else if (axis) {
        // The cage owns the rack. Mirror the last simulated angle for diagnostics.
        J.steer=-J.st.steer/std::max(J.tune.max_steer,.1f);
    } else {
        // Rigid vehicles and the original handling options take a direct angle.
        const float across=glm::dot(J.st.velocity,glm::vec3(J.st.body[0]));
        const bool brush=cage && (J.tune.tyre_model<0 ? tyre::use_brush():J.tune.tyre_model>0);
        const auto kl=car_response::steering_lock(J.tune,driver,J.steer_hold,dt,v_fwd,across,
                                                   brush ? cage_car::brush_peak_angle(J.tune):0.f);
        float limit=cage_car::key_lock(kl);
        if (old_lock) {
            const float lock=std::atan(kl.wheelbase*kl.a_grip/std::max(speed*speed,1.f))+
                             glm::mix(.035f,.085f,kl.held_ramp);
            limit=glm::clamp(lock/std::max(kl.max_steer,.1f),.05f,1.f);
        }
        const float want=steer_in*limit;
        if (g_car_tune_old) {
            const float rate=2.6f/(1.f+speed/25.f)*(std::abs(want)<std::abs(J.steer) ? 2.f:1.f);
            J.steer+=glm::clamp(want-J.steer,-dt*rate,dt*rate);
            applied_steer=J.steer;
        } else {
            const auto turn=car_response::rack_motion(J.steer,want,kl.speed,kl.slip,dt);
            J.steer=turn.end;
            applied_steer=turn.mean;
        }
    }
    // Traction control, as every such car has: when a driven wheel spins (its slip past where
    // a tyre grips best) the throttle is eased until it bites again. Without it full throttle
    // in a low gear spun the rear wheels, and a spinning tyre holds nothing sideways: the
    // car stepped out on a straight road. The handbrake turns it off (a slide is asked for).
    vibe::fn_part([&] {
    {
        float slip = 0.0f;
        for (int w = 0; w < 4; ++w)
            if (J.st.wheel_contact[w] && (w >= 2 || J.tune.front_drive > 0.05f)) slip = std::max(slip, J.st.wheel_slip[w]);
        // (2026-12-04: a WHEELSPIN is a driven wheel turning faster than the road - read from its spin, not from
        //  wheel_slip, which counts a tyre sliding sideways as well: the tyre before the brush tyre reports some of that
        //  on the front wheels at any speed, and the saloon's throttle was held at 43 % from 100 km/h on - 23 s to
        //  160 where it takes 12; and a car sliding through a bend had its power taken away as if it spun its wheels.
        //  VIBE_OLD_TC=1: as before.)
        static const bool old_tc = std::getenv("VIBE_OLD_TC") != nullptr;
        if (!old_tc) {
            slip = 0.0f;
            for (int w = 0; w < 4; ++w)
                if (J.st.wheel_contact[w] && (w >= 2 ? J.tune.front_drive < 0.95f : J.tune.front_drive > 0.05f))
                    slip = std::max(slip, traction::spin_slip(J.st.wheel_spin[w], rolling_radius(J.st,w,J.wheel_radius), v_fwd));
        }
        // (2026-12-03: the muscle car has none worth the name - its wheels may spin twice as far before it eases, and it eases less)
        const bool loose = J.rear_lift > 0.0f && J.tune.front_drive < 0.05f;
        float cut = (hand > 0.5f || donut_now || speed < 4.0f) ? 1.0f : traction::cut_for(slip, loose ? 0.50f : 0.22f, loose ? 1.2f : 2.2f, loose ? 0.65f : 0.40f);      // (from a standstill the wheels may spin: that is how it gets away)
        // THE MUSCLE CAR'S RIGHT FOOT (2026-12-04, the owner: "the muscle car has no grip at all, it only spins.
        // you only hear the engine at full revs"). What it was: 640 Nm x 2.52 x 3.55 is 16 kN at the rear tyres,
        // which hold 8; under 4 m/s nothing eased the throttle at all, and above it only to 65 % - still more than
        // the tyres hold, in first, second AND third. So the wheels spun at the limiter, the box (which changes up
        // by the ROAD's speed) stayed in first, and the engine sat at 6000. Now the throttle is eased by how much
        // FASTER than the road the rear tyres run (their slip speed, m/s): they may run 1 m/s past it (more with
        // speed) - a chirp, the tail light - and from there the throttle comes off, down to 15 %: it
        // launches on a little wheelspin and hooks up. A key is all or nothing, so the pedal goes down over 0.45 s.
        // The handbrake turns it off (a slide asked for); a burnout is the handbrake's. VIBE_OLD_MUSCLE=1: as before.
        static const bool old_muscle = std::getenv("VIBE_OLD_MUSCLE") != nullptr;
        if (loose && !old_muscle) {
            float ss = 0.0f;
            for (int w = 2; w < 4; ++w) if (J.st.wheel_contact[w]) ss = std::max(ss, std::abs(J.st.wheel_spin[w]) * rolling_radius(J.st,w,J.wheel_radius) - std::abs(v_fwd));
            // (measured 2026-12-04 with room 2.2 + 0.06 v over 3: it sat at 4.5 m/s of slip, where the tyres have
            //  let go most of what they hold - 0-100 in 9.3 s. The tyres hold best under 1 m/s.)
            const float room = 1.0f + 0.03f * std::abs(v_fwd);
            cut = hand > 0.5f || donut_now ? 1.0f : glm::clamp(1.0f - (ss - room) / 1.6f, 0.15f, 1.0f);
            static float foot = 0.0f;
            foot = throttle > 0.05f ? std::min(1.0f, foot + dt / 0.45f) : 0.0f;
            if (forward > 0.0f && hand <= 0.5f && !donut_now) forward *= 0.30f + 0.70f * foot;
        }
        if (!old_tc) cut = traction::through_shift(cut, J.tc, J.st.shifting, J.st.clutch);
        J.tc += (cut - J.tc) * std::min(1.0f, dt * (cut < J.tc ? 30.0f : 6.0f));
        if (forward > 0.0f && !circuit_driver_controls()) forward *= J.tc;
    }
    });
    // Sample damage once for both the turbo impulse and the normal motor
    // input. This also updates the drivetrain before fitting each wheel.
    const float epow=car_engine_power(J);
    {   // The turbo boost: a push along the car while Sprint is held and the throttle is down.
        int down = 0;
        for (int w = 0; w < 4; ++w) down += J.st.wheel_contact[w] ? 1 : 0;
        static const bool kTestTurbo = std::getenv("VIBE_TEST_JEEP_TURBO") != nullptr;      // (tests: held all the time)
        const bool want_boost = (in.sprint || kTestTurbo) && !J.tune.electric && !northbank::is_formula(J.dir) &&
                                throttle > 0.05f && epow>0.f && !J.turbo_dry && J.turbo > 0.0f;
        J.boosting = want_boost;
        if (want_boost) {
            J.turbo = std::max(0.0f, J.turbo - dt / 3.2f);
            J.turbo_idle = 0.0f;
            if (J.turbo <= 0.0f) J.turbo_dry = true;
            if (down >= 2) {
                const glm::vec3 com(J.st.body * glm::vec4(0.0f, J.tune.com_height, 0.0f, 1.0f));
                physics_->vehicle_impulse(fwd * (J.tune.mass * 7.5f * dt * epow), com);
            }
            forward = std::max(forward, throttle);      // (no traction control in the way)
        } else {
            J.turbo_idle += dt;
            if (J.turbo_idle > 0.8f) J.turbo = std::min(1.0f, J.turbo + dt / 9.0f);
            if (J.turbo >= 0.25f) J.turbo_dry = false;
        }
    }
    // THE GROUND UNDER EACH WHEEL (2026-11-27, plan A): what the tyre stands on sets its share of the
    // grip and a drag (sand, mud and snow hold a car back). The road, a paved place, a bridge's deck:
    // 1, none. Off them the world's natural ground: sand by the water, snow in winter, rock and
    // scree where it is steep, else grass and dirt. Followed over ~0.15 s (a wheel crossing the
    // road's edge does not jerk the car). VIBE_LOG_CAR_SURFACE=1: every second, what each wheel is on.
    vibe::fn_part([&] {
    {
        static const char* kSurfName[5] = { "road", "grass", "sand", "snow", "rock" };
        static const float kGrip[5] = { 1.00f, 0.80f, 0.68f, 0.52f, 0.86f };
        static const float kDrag[5] = { 0.00f, 0.035f, 0.10f, 0.045f, 0.012f };
        const char* ov = std::getenv("VIBE_CAR_OFFROAD");
        const bool on = !g_car_tune_old && !(ov && ov[0] == '0');
        float grip[4], drag[4];
        PhysicsWorld::WheelFit fit[4]{};
        const auto* wheel_damage=cdmg_ ? cdmg_->car(J,false):nullptr;
        const bool cage_wheels=physics_->vehicle_is_cage();
        for (int w = 0; w < 4; ++w) {
            int kind = 0;
            float gravel=0.f;
            if (on) {
                const glm::vec3 c(J.st.wheel[w][3]);
                const glm::vec3 g = c - glm::normalize(glm::vec3(J.st.body[1])) * rolling_radius(J.st,w,J.wheel_radius);
                const float nat = world_ground_height(g.x, g.z, rt_.water_level, 9);
                // (a DIRT road - highway::on_dirt, the quarry's haul road - is compacted earth: it grips and rolls as
                //  rock does, kind 4, and is not "road": dust, no squeal, ruts for skid marks - below)
                const bool dirt = highway::on_dirt(g.x, g.z);
                const bool hard = !dirt && paved_contact(g,nat);
                if (dirt) kind = 4;
                else if (!hard) {
                    gravel=northbank::gravel_at(g.x,g.z);
                    const float hx = world_ground_height(g.x + 1.0f, g.z, rt_.water_level, 9) - nat;
                    const float hz = world_ground_height(g.x, g.z + 1.0f, rt_.water_level, 9) - nat;
                    const float ny = 1.0f / std::sqrt(1.0f + hx * hx + hz * hz);
                    kind = (nat < rt_.water_level + 1.8f) ? 2 : season_w_[3] > 0.5f ? 3 : ny < 0.80f ? 4 : 1;
                }
            }
            // Use the grit sound and loose chips on gravel. Its own
            // rolling resistance and grip are blended independently.
            J.surf_kind[w] = gravel>.5f ? 4:kind;
            const float k = std::min(1.0f, dt * 7.0f);
            J.surf_grip[w] += (std::lerp(kGrip[kind],northbank::gravel_grip,gravel) - J.surf_grip[w]) * k;
            J.surf_drag[w] += (std::lerp(kDrag[kind],northbank::gravel_drag,gravel) - J.surf_drag[w]) * k;
            grip[w] = J.surf_grip[w]; drag[w] = J.surf_drag[w];
            fit[w].flat=car_tyre_flat(J,w);
            fit[w].loose=std::max(gravel,kind==1 ? .35f:kind==2 ? .66f:kind==4 ? .52f:0.f);
            if (kind==0 && env_)
                fit[w].water=std::clamp(std::max(env_->wet,env_->rain*1.5f),0.f,1.f);
            if (wheel_damage) {
                const auto& st=wheel_damage->st;
                fit[w].history=st.history[w];
                fit[w].gearbox=wheel_damage->running_gear.gearbox;
                fit[w].spoiler_loss=st.aero_damage(w>=2);
                fit[w].arch_rub=st.arch_contact(w,J.tune.wheel_pos[w],J.wheel_radius);
                if (!w) fit[w].impressions=st.impressions;
                fit[w].transmission=wheel_damage->running_gear.transmission(w);
                fit[w].toe=st.align[w].toe;
                fit[w].camber=st.axle_camber(w,J.tune.wheel_pos[w].x);
                fit[w].hub_bend=st.hub_bend[w];
                fit[w].arm_peak=st.arm_peak[w];
            }
            if (!cage_wheels && fit[w].flat) { grip[w] *= 0.45f; drag[w] += 0.18f; }      // (a tyre shot flat: car_shot.cpp - the car pulls to that side)
            if (cdmg_ && !cdmg_->spills.empty()) {
                const auto foot=glm::vec3(J.st.wheel[w][3])-glm::vec3(J.st.body[1])*rolling_radius(J.st,w,J.wheel_radius);
                float wet=1.f;
                for (const auto& spill:cdmg_->spills) {
                    const auto d=foot-spill.point;
                    if (std::abs(d.y)>.25f || d.x*d.x+d.z*d.z>spill.radius*spill.radius) continue;
                    wet=std::min(wet,1.f-(spill.oil?.45f:.14f)*glm::smoothstep(0.f,5.f,spill.life));
                }
                grip[w]*=wet;
            }
            grip[w] *= car_wheel_grip(J, w);         // (a wheel knocked out of line scrubs: car_deform.h grip_left)
        }
        physics_->vehicle_set_surface(grip, drag,fit);
        // THE CAR IN WATER (2026-11-29, after the reference game, whose solver's read-back moves what is in
        // the water): it was only "sand" - a car driven into the river at speed barely slowed. Now per corner
        // (so it pitches and rolls as the water takes it):
        //  - the water's drag on what is under it: 0.5 rho Cd A |w| w, w = the car's velocity against the
        //    current (water_flow_at), A = the car's width x the depth - never more than stops it in a tick;
        //  - lift: rho g x the corner's quarter of the car x its depth, x 0.35 (not watertight: it floats only
        //    once ~0.7 m deep), and the up/down motion damped there.
        // VIBE_LOG_CAR_WATER=1: depth, drag and lift every second.
        vibe::fn_part([&] {
        if (!g_car_tune_old) {
            constexpr float rho = 1000.0f, kL = 4.2f, kW = 1.9f, kH = 1.3f;
            const glm::vec3 up = glm::normalize(glm::vec3(J.st.body[1]));
            float dmax = 0.0f, lift_sum = 0.0f;
            glm::vec3 drag_sum(0.0f);
            for (int w = 0; w < 4; ++w) {
                const glm::vec3 c(J.st.wheel[w][3]);
                const float floor_y = c.y - 0.5f * J.wheel_radius;      // (the underside: half way down the wheel)
                const float d = std::clamp(water_surface_live(c.x, c.z) - floor_y, 0.0f, kH);
                if (d <= 0.0f) continue;
                dmax = std::max(dmax, d);
                const glm::vec2 cur = water_flow_at(c.x, c.z);
                const glm::vec3 vr = J.st.velocity - glm::vec3(cur.x, 0.0f, cur.y);
                const glm::vec3 vh(vr.x, 0.0f, vr.z);
                const float sp = glm::length(vh);
                if (sp > 1e-3f) {
                    const float A = kW * d;
                    const float F = 0.5f * rho * 1.0f * A * sp * sp * 0.25f;      // (a quarter: each corner)
                    const float Imax = 0.25f * J.tune.mass * sp * 0.5f;            // (never more than half stops it in a tick)
                    const glm::vec3 I = -vh / sp * std::min(F * dt, Imax);
                    physics_->vehicle_impulse(I, c);
                    drag_sum += I / std::max(dt, 1e-4f);
                }
                const float lift = rho * J.tune.gravity * 0.35f * (0.25f * kL * kW) * d;      // (the car's own fall, 14.2: its weight is mass x that)
                const float vy = glm::dot(J.st.velocity, up);
                const float damp = -vy * 0.25f * J.tune.mass * 1.2f * (d / kH);
                physics_->vehicle_impulse(up * ((lift + damp) * dt), c);
                lift_sum += lift;
            }
            J.water_depth = dmax;
            if (static const bool lw = std::getenv("VIBE_LOG_CAR_WATER") != nullptr; lw && frame_number_ % 60 == 0 && dmax > 0.0f)
                log::infof("[car] %s in water %.2f m: drag %.0f N, lift %.0f N (weight %.0f N), %.1f km/h",
                           J.dir.c_str(), double(dmax), double(glm::length(drag_sum)), double(lift_sum), double(J.tune.mass * J.tune.gravity), double(speed * 3.6f));
        }
        });
        if (static const bool ls = std::getenv("VIBE_LOG_CAR_SURFACE") != nullptr; ls && frame_number_ % 60 == 0)
            log::infof("[car] %s on %s/%s/%s/%s, grip %.2f %.2f %.2f %.2f, %.0f km/h, springs %.2f %.2f %.2f %.2f",
                       J.dir.c_str(), kSurfName[J.surf_kind[0]], kSurfName[J.surf_kind[1]], kSurfName[J.surf_kind[2]], kSurfName[J.surf_kind[3]],
                       double(grip[0]), double(grip[1]), double(grip[2]), double(grip[3]), double(speed * 3.6f),
                       double(J.st.suspension[0]), double(J.st.suspension[1]), double(J.st.suspension[2]), double(J.st.suspension[3]));
    }
    });
    // AIR CONTROL (plan A): with no wheel on the ground the throttle tips the nose down, the brake
    // up, the steering turns the car - a little, as in the reference off-road game.
    {
        int down = 0;
        for (int w = 0; w < 4; ++w) down += J.st.wheel_contact[w] ? 1 : 0;
        // (only after a third of a second off the ground: a car that drops off an edge or skips over a
        //  bump is not turned by the driver's steering and throttle - that tipped cars sliding off a road
        //  over an embankment, 2026-11-27)
        J.air_t = down == 0 ? J.air_t + dt : 0.0f;
        if (down == 0 && J.air_t > 0.35f && J.tune.air_control > 0.0f && glm::length(J.st.angular_velocity) < 4.0f) {
            const glm::mat3 R(J.st.body);
            const float k = J.tune.air_control * 2.2f * J.tune.mass * 1.1f * dt;      // (about 2 rad/s2: the inertia taken as the mass x 1.1 m2)
            physics_->vehicle_angular_impulse(glm::normalize(R[0]) * (-throttle * k) + glm::normalize(R[1]) * (-steer_in * 0.8f * k));
        }
    }
    // The EVs reverse the same fixed reduction. Taper reverse torque before 30 km/h.
    if (J.tune.electric && forward < 0.f)
        forward *= std::clamp((8.3f + v_fwd) / 2.f, 0.f, 1.f);
    if (epow <= 0.0f) J.burnout = false;
    physics_->vehicle_burnout(J.burnout);
    if (J.burnout) {
        // (all the engine has to the wheels; the brake pedal holds the front ones - the rear's
        //  brake torque is taken away by vehicle_burnout - and the handbrake is not used)
        forward = std::clamp(throttle, 0.0f, 1.0f) * epow; brake = 1.0f;
        J.throttle_in = forward;
        physics_->vehicle_input(forward, applied_steer, brake, 0.0f, dt, forward, axis);
        J.brake_in = 1.0f;
    } else {
    // HILL HOLD (2026-12-04, with the slopes' round): no pedal, the car all but standing on a slope of over 3
    // degrees - the brake holds it (it rolled away down every hill it was stopped on), and for a quarter second
    // after the pedal goes down, while the clutch takes up. Not a brake the driver asked for: the lamps stay dark.
    // VIBE_OLD_SLOPE=1: none.
    float hold = 0.0f;
    {
        static const bool old_slope = std::getenv("VIBE_OLD_SLOPE") != nullptr;
        static float since = 1.0f;
        const glm::vec3 up_b = glm::normalize(glm::vec3(J.st.body[1]));
        const bool steep = up_b.y < 0.9986f && up_b.y > 0.3f;
        since = std::abs(throttle) < 0.05f ? 0.0f : since + dt;
        if (!old_slope && steep && speed < 0.8f && brake <= 0.0f && hand < 0.5f && since < 0.25f && (J.st.wheel_contact[0] || J.st.wheel_contact[1] || J.st.wheel_contact[2] || J.st.wheel_contact[3])) hold = 1.0f;
    }
    forward *= epow;
    J.throttle_in = std::abs(forward);       // (what the engine is asked for: its sound's load)
    const float pedal=forward>0 ? std::max(forward,std::clamp(throttle,0.f,1.f)*epow):0.f;
    physics_->vehicle_input(forward,applied_steer+car_steer_bias(J),std::max(brake,hold),hand,dt,pedal,axis);
    J.brake_in = std::max(brake, hand);
    }
    if (static const bool tp = std::getenv("VIBE_TEST_PAD") != nullptr; tp && frame_number_ % 30 == 0)      // (the synthetic controller's test: what the car made of it - window.cpp)
        log::infof("[pad] car: pedal %+.2f wheel %+.2f handbrake %.0f turbo %d -> %.0f km/h, gear %d, lights %d, view %d, look-back %d, heading %.0f deg",
                   double(throttle), double(steer_in), double(hand), int(in.sprint), double(glm::length(J.st.velocity) * 3.6f), J.st.gear, int(J.lights_on), J.cam_mode, int(J.look_back), double(glm::degrees(std::atan2(-J.st.body[2].x, J.st.body[2].z))));
    // The driver's hands are full: no walking, shooting or jumping.
    in.fwd = in.back = in.left = in.right = in.jump = in.sprint = in.crawl = false;
    in.move_x = in.move_y = 0.0f;
    J.look_held = in.alt_fire_held || in.look_x != 0.0f || in.look_y != 0.0f;      // (the right mouse button, or the controller's right stick: look round - jeep_after_sim)
    if (J.look_back && !in.car.look_back) J.orbit_yaw = J.orbit_pitch = J.cockpit_yaw = J.cockpit_pitch = 0.0f;      // (let go: straight back to the road, no swing round)
    J.look_back = in.car.look_back;
    in.fire = in.fire_held = in.alt_fire_held = false;
}

// Every part of a car where the car's state says it is.
void VulkanEngine::jeep_place(JeepState& J, const PhysicsWorld::VehicleState& prev, float dt) {
    const glm::mat4& B = J.st.body;
    if (J.shuttle_slot >= 0 && B[3].y > -5000.f) {
        // Damage can also request a new pose outside the vehicle collision tick.
        J.shuttle_hit = true;
        if (size_t(J.shuttle_slot) < bus_shown_.size()) bus_shown_[J.shuttle_slot] = 0;
    }
    // Bridge the worker and GPU latency using the measured end shortening.
    // Only the attached skin is affected. Wheels and debris keep their poses.
    glm::mat4 skin = B;
    if (cdmg_) if (auto* c=cdmg_->car(J,false); c && c->changes!=c->drawn) {
        const auto& cage=c->st.cage;
        const auto& shown=c->draw_pos.size()==cage.pos.size() ? c->draw_pos : cage.rest;
        if (cage.valid() && cage.pos.size()>=8) {
            auto ends=[](const auto& points) {
                glm::vec2 z(0);
                for (size_t i=0;i<4;++i) z+=glm::vec2(points[i].z,points[points.size()-4+i].z);
                return z*0.25f;
            };
            const auto from=ends(shown), to=ends(cage.pos);
            const float length=from.y-from.x;
            if (length>1 && to.y-to.x<length-0.01f) {
                const float scale=std::max(0.6f,(to.y-to.x)/length);
                skin[2]=B[2]*scale;
                skin[3]+=B[2]*(0.5f*(to.x+to.y-scale*(from.x+from.y)));
            }
        }
    }
    // -- the parts --
    auto place = [&](size_t i, const glm::mat4& m, const glm::mat4& m_prev, bool rolling = false) {
        CastleMeshGpu& g = jeep_draw_[i];
        g.rolling_wheel = rolling;
        g.xf_prev = m_prev; g.xf = m;
        // (lamps: lit when they are on - emissive.a = 2: by day as by night)
        const uint8_t kd = J.kind[i - J.draw_first];
        // (2026-12-03: each lamp SECTION by itself - low beam, running lights, tail, brake, indicators, reverse: car_lamps.cpp)
        if (kd) g.emissive = car_lamp_emissive(J, kd);
        glm::vec3 lo(1e9f), hi(-1e9f);
        const auto& b = J.local[i - J.draw_first];
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 c((k & 1) ? b.second.x : b.first.x, (k & 2) ? b.second.y : b.first.y, (k & 4) ? b.second.z : b.first.z);
            const glm::vec3 w(m * glm::vec4(c, 1.0f));
            lo = glm::min(lo, w); hi = glm::max(hi, w);
        }
        g.bmin = lo; g.bmax = hi;
    };
    size_t at = J.draw_first;
    for (size_t i = 0; i < J.n_body; ++i) place(at++, skin, J.body_prev);
    const glm::mat4 flip = glm::rotate(glm::mat4(1.0f), 3.14159265f, glm::vec3(0.0f, 1.0f, 0.0f));
    // (2026-12-05, an articulated machine - the roller: its front half turned about the pivot by what drives the circle the
    //  physics' steered front wheels drive; the front wheels drawn with it - engine/machine_drive.h)
    const float art_d = J.n_front ? machine::wheel_yaw(B, J.st.wheel[0]) : 0.0f, art_dp = J.n_front ? machine::wheel_yaw(J.body_prev, prev.wheel[0]) : 0.0f;
    const float art_g = machine::artic_angle(art_d), art_gp = machine::artic_angle(art_dp);
    glm::mat4 rear_m[2], rear_mp[2];
    bool rear_rolling[2]{};
    for (int w = 0; w < 4; ++w) {
        const bool left = (w % 2) == 0;                      // (the mesh's outer face looks to +x)
        glm::mat4 m = car_wheel_m(J, w, left ? J.st.wheel[w] * flip : J.st.wheel[w]);      // (or come off: car_damage.cpp)
        glm::mat4 mp = car_wheel_m(J, w, left ? prev.wheel[w] * flip : prev.wheel[w]);
        if (J.n_front && w < 2) { m = machine::front_wheel_m(B, m, art_d, J.front_pivot, art_g); mp = machine::front_wheel_m(J.body_prev, mp, art_dp, J.front_pivot, art_gp); }
        if (w >= 2 && J.rear_lift > 0.0f) {      // (larger rear wheels: state/jeep.h rear_lift)
            m[3] += glm::vec4(glm::normalize(glm::vec3(B[1])) * J.rear_lift, 0.0f);
            mp[3] += glm::vec4(glm::normalize(glm::vec3(J.body_prev[1])) * J.rear_lift, 0.0f);
        }
        if (w >= 2) { rear_m[w - 2] = m; rear_mp[w - 2] = mp; }
        // THE HUB CARRIER: the wheel's place and axle (so it steers, and rides the suspension), the body's up -
        // no spin. A wheel that has come off takes its caliper along (car_wheel_m).
        const glm::mat4 hm = car_hub::carrier(m, B), hmp = car_hub::carrier(mp, J.body_prev);
        const bool rolling = car_hub::rolling(m, hm, mp, hmp);
        if (w >= 2) rear_rolling[w - 2] = rolling;
        for (size_t i = 0; i < J.n_wheel; ++i) {
            const bool hub = i < 32 && (J.wheel_hub >> i & 1u);
            place(at++, hub ? hm : m, hub ? hmp : mp, rolling && !hub);
        }
    }
    J.steer_wheel += (J.st.steer - J.steer_wheel) * std::min(1.0f, dt * 12.0f);
    auto steer_m = [&](const glm::mat4& body, float a) {
        return body * glm::translate(glm::mat4(1.0f), J.steering_hub) *
               glm::rotate(glm::mat4(1.0f), glm::radians(-J.steering_tilt), glm::vec3(1.0f, 0.0f, 0.0f)) *
               glm::rotate(glm::mat4(1.0f), a * 9.0f, glm::vec3(0.0f, 0.0f, 1.0f));
    };
    for (size_t i = 0; i < J.n_steer; ++i) place(at++, steer_m(skin, J.steer_wheel), steer_m(J.body_prev, J.steer_wheel));
    // The doors: the driver's stands open for a moment when the player gets in or out; either
    // opens for an NPC getting in or out (door_want). Open and shut in under half a second.
    glm::mat4 door_now[2] = { B, B }, door_was[2] = { J.body_prev, J.body_prev };      // (each door's place: its window goes with it)
    if (J.driving != J.was_driving) { J.was_driving = J.driving; J.door_hold = 1.0f; }
    J.door_hold = std::max(0.0f, J.door_hold - dt);
    for (int sd = 0; sd < 2; ++sd) {
        const float want = std::max(J.door_want[sd], sd == 0 && J.door_hold > 0.0f ? 1.0f : 0.0f);
        J.door[sd] += std::clamp(want - J.door[sd], -dt / 0.45f, dt / 0.40f);
        float k = J.door[sd] * J.door[sd] * (3.0f - 2.0f * J.door[sd]);
        if (J.door_drive[sd] >= 0.0f) { k = std::min(J.door_drive[sd], 1.0f); J.door[sd] = k; }      // (a hand on it: car_entry.cpp - the angle is the hand's, eased already)
        // A buckled door aperture limits hinge travel. Keep the exit
        // controls available even when the opening animation is obstructed.
        if (cdmg_) if (auto* damage=cdmg_->car(J,false); damage && (damage->st.jammed&(1u<<sd))) k*=.07f;
        // VIBE_TEST_DOORS=<0..1>: every car's front doors held that far open - for pictures of their edges and the opening
        static const float held = std::getenv("VIBE_TEST_DOORS") ? std::clamp(float(std::atof(std::getenv("VIBE_TEST_DOORS"))), 0.0f, 1.0f) : -1.0f;
        if (held >= 0.0f) k = held;
        const float ang = (sd == 0 ? -1.0f : 1.0f) * J.door_open_rad * k;              // (64 degrees or so by kind, outward)
        auto door_m = [&](const glm::mat4& body) {
            return body * glm::translate(glm::mat4(1.0f), J.door_hinge[sd]) * glm::rotate(glm::mat4(1.0f), ang, glm::vec3(0.0f, 1.0f, 0.0f)) *
                   glm::translate(glm::mat4(1.0f), -J.door_hinge[sd]);
        };
        door_now[sd] = car_piece_m(J, sd + 1, door_m(skin), false); door_was[sd] = car_piece_m(J, sd + 1, door_m(J.body_prev), true);
        for (size_t i = 0; i < J.n_door[sd]; ++i) place(at++, door_now[sd], door_was[sd]);
    }
    // The pieces that come off (car_damage.cpp): attached, hanging loose, or fallen.
    for (int p = 3; p < car_damage::kPieces; ++p)
        for (size_t i = 0; i < J.n_piece[p]; ++i) place(at++, car_piece_m(J, p, skin, false), car_piece_m(J, p, J.body_prev, true));
    for (size_t w=0;w<J.n_cap[0];++w) {
        const int key=car_damage::kWheelBit+int(w);
        place(at++,car_cap_m(J,key,skin),car_cap_m(J,key,J.body_prev));
    }
    for (int p = 1; p < car_damage::kPieces; ++p)
        for (size_t i = 0; i < J.n_cap[p]; ++i) place(at++, car_cap_m(J, p, skin), car_cap_m(J, p, J.body_prev));
    // The windows (car_damage.cpp car_window_m): with the piece that holds them; broken, gone; a door's wound down.
    for (int w = 0; w < 6; ++w) {
        const int h = J.win_host[w];
        const glm::mat4 now = h == 1 || h == 2 ? door_now[h - 1] : h > 2 ? car_piece_m(J, h, skin, false) : skin;
        const glm::mat4 was = h == 1 || h == 2 ? door_was[h - 1] : h > 2 ? car_piece_m(J, h, J.body_prev, true) : J.body_prev;
        for (size_t i = 0; i < J.n_win[w]; ++i) place(at++, car_window_m(J, w, now), car_window_m(J, w, was));
    }
    // (2026-12-05) the machines' own: a tandem's other axle, as the rear wheel of its side; an articulated front half
    for (size_t a = 0; a < J.n_xaxle; ++a)
        for (int s = 0; s < 2; ++s)
            for (size_t i = 0; i < J.n_xwheel; ++i)
                place(at++, machine::extra_axle_m(B, rear_m[s], J.xaxle_dz[a]), machine::extra_axle_m(J.body_prev, rear_mp[s], J.xaxle_dz[a]), rear_rolling[s]);
    for (size_t i = 0; i < J.n_front; ++i) place(at++, machine::artic_m(B, J.front_pivot, art_g), machine::artic_m(J.body_prev, J.front_pivot, art_gp));
}

// After the physics ticks: where everything is now - the parts, the driver, the camera.
void VulkanEngine::jeep_after_sim(float dt) {
    jeep_ride_place();
    cars_snow_tick(dt);
    car_damage_tick(dt);                    // (blows and scrapes of this step, fallen pieces, bent meshes: car_damage.cpp)
    if (scree_) scree_->dust_fall(*this, dt);      // (a rockfall's dust goes into the same smoke)
    car_smoke_tick(dt);                     // (exhaust puffs, NPC cars' locked wheels, the vortons smoke rolls with: car_smoke.cpp)
    car_entry_tick(dt);                     // (getting in or out: the body's plan, the door, the camera - car_entry.cpp)
    // A DAMAGED ENGINE SMOKES (car_damage.cpp car_engine_health): from its deck, below 75 % - thin and pale
    // at first, thick and black when it is nearly gone, a dark column from a dead one. For every car near
    // the eye (a crashed car left standing goes on smoking); the puffs rise from it and are not kept out of
    // the body's box as the tyres' are. (2026-12-04: only where the GPU particles are off - else car_smoke.cpp puts it into the
    // smoke volume, one fluid with the tyre smoke)
    if (cdmg_ && !gpup::on())
        for (JeepState* c : jeep_all_) {
            if (!c || !c->posed) continue;
            auto it = cdmg_->cars.find(c);
            if (it == cdmg_->cars.end() || !it->second) continue;
            const float h = car_engine_health(*c);
            if (h >= 0.75f || glm::distance(glm::vec3(c->st.body[3]), player_.eye_position()) > 250.0f) continue;
            CarDamageState::Car& C = *it->second;
            const float k = glm::smoothstep(0.75f, 0.08f, h);
            C.smoke_acc += dt * (3.0f + 16.0f * k);
            const glm::vec3 lo = C.model ? C.model->shape.lo : glm::vec3(-0.9f, 0.2f, -2.2f);
            const glm::vec3 hi = C.model ? C.model->shape.hi : glm::vec3(0.9f, 1.4f, 2.2f);
            static const car_damage::Pieces fallback{};
            const auto& parts=C.model ? C.model->pieces:fallback;
            const float deck=C.model ? parts.deck_height(C.model->shape):lo.y+.55f*(hi.y-lo.y);
            const glm::mat4& B = c->st.body;
            const glm::vec3 up = glm::normalize(glm::vec3(B[1]));
            while (C.smoke_acc >= 1.0f) {
                C.smoke_acc -= 1.0f;
                if (c->puffs.size() >= 480u) break;
                JeepState::Puff p;
                const glm::vec3 l((rnd01()-.5f)*.5f*(hi.x-lo.x),deck+.03f,parts.engine_z(lo.z,hi.z,.15f+.2f*rnd01()));
                p.p = glm::vec3(B * glm::vec4(car_damage::on_crushed(C.st.cage,l),1.f));
                p.v = c->st.velocity * 0.3f + up * (0.7f + 1.3f * k) + glm::vec3(rnd01() - 0.5f, 0.0f, rnd01() - 0.5f) * 0.4f;
                p.age = 0.0f; p.life = (2.2f + 2.5f * k) * (0.75f + 0.5f * rnd01());
                p.size = 0.22f + 0.35f * k + 0.1f * rnd01(); p.seed = rnd01() * 40.0f;
                p.bright = glm::mix(0.85f, 0.10f, glm::smoothstep(0.55f, 0.15f, h));
                p.engine = true;
                c->puffs.push_back(p);
            }
        }
    // TYRE SMOKE AGES FOR EVERY CAR, EVERY FRAME. It aged only inside jeep_marks, which runs for the car
    // simulated here and for another machine's car when its state comes in: the smoke of a car left
    // (another one taken, the car no longer simulated here, a remote car whose states stopped) stood
    // in the air for ever. Making it and ageing it are apart now: every puff has its life, always spent.
    for (JeepState* c : jeep_all_)
        if (c && !c->puffs.empty()) {
            for (auto& p : c->puffs) {
                p.age += dt; p.p += p.v * dt;
                p.v *= std::exp(-2.2f * dt); p.v.y += 0.5f * dt;
                p.size += (1.5f - 0.5f * std::min(p.age, 1.0f)) * dt;
            }
            c->puffs.erase(std::remove_if(c->puffs.begin(), c->puffs.end(), [](const JeepState::Puff& p) { return !(p.age < p.life); }), c->puffs.end());
        }
    if (static const bool ls = std::getenv("VIBE_LOG_JEEP") != nullptr; ls && frame_number_ % 60 == 0) {
        size_t n = 0, cars = 0; float oldest = 0.0f;
        for (const JeepState* c : jeep_all_) if (c && !c->puffs.empty()) { n += c->puffs.size(); ++cars; for (const auto& p : c->puffs) oldest = std::max(oldest, p.age); }
        log::infof("[jeep] tyre smoke: %zu puffs on %zu cars, the oldest %.1f s", n, cars, double(oldest));
    }
    const bool movie = showcase::active == showcase::Drive && jeep_ && jeep_->driving;
    if (!jeep_ || (!movie && !jeep_->spawned) || !physics_) return;
    JeepState& J = *jeep_;
    J.body_prev = J.st.body;
    PhysicsWorld::VehicleState prev = J.st;
    if (movie) {
        if (!road_movie_pose(J,dt,int(frame_number_))) return;
        if (!J.cam_init || showcase::cut) {
            prev = J.st;
            J.body_prev = J.st.body;
            prev_view_proj_valid_ = false;
        }
    } else {
        // The physics moves in steps of 1 / 120 s and a frame holds one of them, or two, or none:
        // drawn where the last step left it, the car moved by a different amount every frame
        // (at 100 km/h a step is 23 cm) - it shook against the road and the camera. So it is
        // drawn between the last two steps, as far along as the time not yet simulated
        // (the player is drawn the same way: world_render.cpp, render_pos).
        PhysicsWorld::VehicleState cur, old;
        physics_->vehicle_state(cur);
        J.st = cur;
        static const bool kRaw = std::getenv("VIBE_TEST_JEEP_RAW") != nullptr;      // (tests: as it was, the last step's place)
        if (!kRaw && physics_->vehicle_state_prev(old)) {
            vehicle_pose::interpolate(J.st, old, physics_accumulator_ * 120.0f);
        }
    }
    const glm::mat4& B = J.st.body;
    jeep_place(J, prev, dt);
    jeep_marks(J, dt);
    // VIBE_LOG_CAR_RIDE=1: how the driven car rides, every second - the most body roll and pitch,
    // the springs' shortest and longest, the most sideways g, how long all four wheels were down,
    // and what the cage's simulation cost (ms a frame).
    if (static const bool lr = std::getenv("VIBE_LOG_CAR_RIDE") != nullptr; lr && J.driving && dt > 0.0f) {
        static float t_acc = 0.0f, roll_max = 0.0f, pitch_max = 0.0f, smin = 9.0f, smax = 0.0f, g_max = 0.0f, down_t = 0.0f, twist_max = 0.0f;
        static int frames = 0;
        const glm::mat4& Bb = J.st.body;
        roll_max = std::max(roll_max, std::abs(glm::degrees(std::asin(glm::clamp(Bb[0].y, -1.0f, 1.0f)))));
        pitch_max = std::max(pitch_max, std::abs(glm::degrees(std::asin(glm::clamp(Bb[2].y, -1.0f, 1.0f)))));
        for (int w = 0; w < 4; ++w) { smin = std::min(smin, J.st.suspension[w]); smax = std::max(smax, J.st.suspension[w]); }
        const glm::vec3 vh(J.st.velocity.x, 0.0f, J.st.velocity.z);
        g_max = std::max(g_max, std::abs(J.st.angular_velocity.y) * glm::length(vh) / 9.81f);
        if (J.st.wheel_contact[0] && J.st.wheel_contact[1] && J.st.wheel_contact[2] && J.st.wheel_contact[3]) down_t += dt;
        twist_max = std::max(twist_max, std::abs(jeep_flex().x) * 4.0f * 57.2958f);
        t_acc += dt; ++frames;
        if (t_acc >= 1.0f) {
            const double cms = physics_->vehicle_take_cage_ms();
            log::infof("[car ride] %s%s %.0f km/h: roll up to %.1f deg, pitch up to %.1f deg, springs %.3f .. %.3f m, up to %.2f g across, four wheels down %.0f %% of the time; cage %.3f ms a frame; gear %d, %.0f rpm, rear wheel %.1f rad/s, throttle %.2f; body twist as drawn up to %.2f deg over 4 m (x%.1f)",
                       J.dir.c_str(), physics_->vehicle_is_cage() ? " (cage)" : " (rigid)", double(glm::length(J.st.velocity) * 3.6f), double(roll_max), double(pitch_max),
                       double(smin), double(smax), double(g_max), double(100.0f * down_t / t_acc), cms / std::max(frames, 1), J.st.gear, double(J.st.rpm), double(J.st.wheel_spin[2]), double(J.throttle_in), double(twist_max), double(J.flex_show));
            t_acc = 0.0f; roll_max = pitch_max = g_max = down_t = twist_max = 0.0f; smin = 9.0f; smax = 0.0f; frames = 0;
        }
    }

    // -- on its roof or its side and at rest: it is put back on its wheels --
    const float up_y = B[1].y;
    if (up_y < 0.35f && glm::length(J.st.velocity) < 0.8f) {
        J.upside_t += dt;
        if (J.upside_t > 2.5f) {
            const glm::vec3 p(B[3]);
            const glm::vec3 f = -glm::vec3(B[2]);
            physics_->vehicle_teleport(p + glm::vec3(0.0f, 1.0f, 0.0f), std::atan2(-f.x, -f.z));
            J.upside_t = 0.0f;
        }
    } else J.upside_t = 0.0f;

    // (how evenly it moves in the picture: the most a frame's step differed from speed x time)
    static float uneven = 0.0f;
    if (dt > 0.0f) uneven = std::max(uneven, std::abs(glm::length(glm::vec3(B[3]) - glm::vec3(J.body_prev[3])) - glm::length(J.st.velocity) * dt));
    if (static const bool lg2 = std::getenv("VIBE_LOG_JEEP") != nullptr; lg2 && frame_number_ % 60 == 0) {
        log::infof("[jeep] uneven by %.3f m at most over the last 60 frames (frame %.1f ms)", double(uneven), double(dt) * 1000.0);
        uneven = 0.0f;
    }
    // (VIBE_LOG_JEEP: every change of gear - from which engine speed, at what road speed, how hard the pedal was down)
    if (static const bool lg3 = std::getenv("VIBE_LOG_JEEP") != nullptr; lg3) {
        static int gear_was = 0; static float rpm_was = 0.0f, rpm_top = 0.0f;
        rpm_top = std::max(rpm_top, J.st.rpm);
        if (J.st.gear != gear_was) {
            log::infof("[jeep] %s: gear %d -> %d from %.0f rpm (the most in that gear %.0f of %.0f) at %.0f km/h, pedal %.2f", J.dir.c_str(), gear_was, J.st.gear,
                       double(rpm_was), double(rpm_top), double(J.tune.engine_max_rpm), double(glm::length(J.st.velocity) * 3.6f), double(J.throttle_in));
            gear_was = J.st.gear; rpm_top = 0.0f;
        }
        rpm_was = J.st.rpm;
    }
    if (static const bool lg = std::getenv("VIBE_LOG_JEEP") != nullptr; lg && frame_number_ % 60 == 0)
        log::infof("[jeep] pos (%.1f, %.2f, %.1f) speed %.1f km/h gear %d rpm %.0f contact %d%d%d%d up %.2f driving %d | springs %.2f %.2f %.2f %.2f ground %.2f",
                   double(B[3].x), double(B[3].y), double(B[3].z), double(glm::length(J.st.velocity) * 3.6f), J.st.gear, double(J.st.rpm),
                   int(J.st.wheel_contact[0]), int(J.st.wheel_contact[1]), int(J.st.wheel_contact[2]), int(J.st.wheel_contact[3]), double(B[1].y), int(J.driving),
                   double(J.st.suspension[0]), double(J.st.suspension[1]), double(J.st.suspension[2]), double(J.st.suspension[3]),
                   double(world_ground_height(B[3].x, B[3].z, rt_.water_level, 9)));
    if (!J.driving) { J.fov_extra = 0.0f; J.boost_k = 0.0f; return; }
    // -- the camera: behind and above, looking where the player looks --
    // The player's yaw / pitch are the camera's (the mouse and the stick turn them as on
    // foot). Left alone for a moment while moving, the view swings back behind the jeep.
    const glm::vec3 f = -glm::vec3(B[2]);
    const float speed = glm::length(J.st.velocity);
    // -- the speed in the view: a few degrees wider with speed, more with the boost, eased in
    //    and out; and a small shake while the boost pushes (jeep_fov_extra, world_render.cpp) --
    {
        J.boost_k += ((J.boosting ? 1.0f : 0.0f) - J.boost_k) * (1.0f - std::exp(-dt * (J.boosting ? 4.0f : 1.6f)));
        static const float kFovSpeed = std::getenv("VIBE_CAR_FOV_SPEED") ? float(std::atof(std::getenv("VIBE_CAR_FOV_SPEED"))) : 5.0f;
        static const float kFovBoost = std::getenv("VIBE_CAR_FOV_BOOST") ? float(std::atof(std::getenv("VIBE_CAR_FOV_BOOST"))) : 6.0f;
        const float want = kFovSpeed * glm::smoothstep(15.0f, 55.0f, speed) + kFovBoost * J.boost_k;
        J.fov_extra += (want - J.fov_extra) * (1.0f - std::exp(-dt * (want > J.fov_extra ? 3.0f : 1.5f)));
    }
    static const bool kCamOld = std::getenv("VIBE_CAR_CAM_OLD") != nullptr;      // (tests: the chase view as before 2026-11-27 - no easing in a roll, the origin as pivot)
    // HOW MUCH IT TUMBLES (0 on its wheels .. 1 rolling or in the air): on its side, wheels off
    // the ground, turning fast about a level axis. The chase view goes soft while it does - it
    // keeps the horizon and its own heading and lets the car turn over in front of it, instead
    // of following every turn of the body (2026-11-27: "when the car is rolling the camera moves
    // erratically"). On its wheels again it closes in as before.
    {
        int down = 0;
        for (int w = 0; w < 4; ++w) down += J.st.wheel_contact[w] ? 1 : 0;
        const glm::vec3 av = J.st.angular_velocity;
        const float level_spin = glm::length(glm::vec2(av.x, av.z));
        const float want = std::max({ 1.0f - glm::smoothstep(0.55f, 0.85f, B[1].y), down == 0 ? glm::smoothstep(0.2f, 0.6f, std::abs(J.st.velocity.y) + level_spin * 0.3f) : 0.0f,
                                       glm::smoothstep(1.2f, 3.0f, level_spin) });
        J.cam_tumble += (want - J.cam_tumble) * (1.0f - std::exp(-dt * (want > J.cam_tumble ? 10.0f : 1.6f)));
        if (kCamOld) J.cam_tumble = 0.0f;
    }
    // The way it heads on the ground plan: its nose flattened - but a nose that points at the sky
    // or the ground says nothing of that, so then the way it moves, and with neither the last one.
    {
        glm::vec2 h(f.x, f.z);
        const float hl = glm::length(h);
        glm::vec2 want = J.cam_head;
        const glm::vec2 vel(J.st.velocity.x, J.st.velocity.z);
        const float w_nose = glm::smoothstep(0.25f, 0.6f, hl) * (1.0f - J.cam_tumble), w_vel = glm::smoothstep(2.0f, 6.0f, glm::length(vel)) * J.cam_tumble;
        if (w_nose + w_vel > 1e-3f) {
            glm::vec2 m = (hl > 1e-3f ? h / hl : glm::vec2(0.0f)) * w_nose + (glm::length(vel) > 1e-3f ? glm::normalize(vel) : glm::vec2(0.0f)) * w_vel;
            if (glm::length(m) > 1e-3f) want = glm::normalize(m);
        }
        if (!J.cam_init) J.cam_head = want;
        J.cam_head = glm::normalize(J.cam_head + (want - J.cam_head) * std::min(1.0f, dt * glm::mix(12.0f, 2.0f, J.cam_tumble)) + glm::vec2(1e-6f, 0.0f));
    }
    const float car_yaw = kCamOld ? std::atan2(f.x, -f.z) : std::atan2(J.cam_head.x, -J.cam_head.y);
    // As in other driving games: the view stays behind the jeep by itself and turns with it,
    // a little late. Holding the right mouse button the mouse looks round the jeep; let go
    // and the view comes back behind it.
    static float last_yaw = 0.0f, last_pitch = 0.0f;
    // (2026-12-03, "when stepping in a car the camera position is too low": the chase view looked at the boot
    //  from just over the roof - 0.35 m higher and a little steeper now, so the road ahead shows over the car.
    //  VIBE_CAR_CAM_LOW=1: as it was.)
    static const bool kCamLow = std::getenv("VIBE_CAR_CAM_LOW") != nullptr;
    const float kPitch = kCamLow ? -0.20f : -0.25f;
    if (!J.cam_init) { J.cam_yaw = car_yaw; J.orbit_yaw = J.orbit_pitch = 0.0f; J.cockpit_yaw = J.cockpit_pitch = 0.0f; last_yaw = player_.yaw; last_pitch = player_.pitch; }
    const float d_yaw = std::remainder(player_.yaw - last_yaw, 6.2831853f), d_pitch = player_.pitch - last_pitch;
    // FROM THE DRIVER'S SEAT (the fourth view of the middle mouse button): the eye where the
    // driver's is, looking along the car - with its pitch AND its roll (the view is fixed to the body).
    // The right mouse button held: the head turns where the mouse says, as far as a neck turns
    // (110 degrees each way, 60 up, 45 down); let go and it comes back to the road.
    // VIBE_COCKPIT_EYE=<x>,<y>,<z>: where the eye is from the driver's hips (the car's frame).
    if (J.cam_mode == 3) {
        if (J.look_held) {
            J.cockpit_yaw = glm::clamp(J.cockpit_yaw + d_yaw, -1.92f, 1.92f);
            J.cockpit_pitch = glm::clamp(J.cockpit_pitch + d_pitch, -0.78f, 1.05f);
        } else {
            J.cockpit_yaw -= J.cockpit_yaw * std::min(1.0f, dt * 5.0f);
            J.cockpit_pitch -= J.cockpit_pitch * std::min(1.0f, dt * 5.0f);
        }
        if (J.look_back) { J.cockpit_yaw = 3.14159265f; J.cockpit_pitch = 0.0f; }      // (the controller's look back: through the rear window)
        static const bool kEyeSet = std::getenv("VIBE_COCKPIT_EYE") != nullptr;
        static const glm::vec3 kEye = [] { glm::vec3 e(0.0f, 0.70f, -0.10f); if (const char* s = std::getenv("VIBE_COCKPIT_EYE")) std::sscanf(s, "%f,%f,%f", &e.x, &e.y, &e.z); return e; }();
        glm::vec3 eye(B * glm::vec4(kEyeSet ? J.hip + kEye : J.seat_eye(), 1.0f));      // (per car: state/jeep.h seat_eye)
        // (2026-11-27, "in-car view is not rotating when the car crashes": the view is the BODY's -
        //  pitch, roll, upside down and all - followed within ~50 ms so a jolt's sharpest edge is
        //  taken off, never held level; the head's turn is laid on top in the car's own frame.
        //  The yaw and pitch of the line of sight go to the player as ever, the roll about it to
        //  world_render.cpp (jeep_view_roll). VIBE_COCKPIT_LEVEL=1: as before - pitch only.)
        // (VIBE_TEST_COCKPIT_LOOK=<yaw>,<pitch>: the head turned that far, radians - a passenger looking out of the side: captures)
        if (static const char* cl = std::getenv("VIBE_TEST_COCKPIT_LOOK"); cl) std::sscanf(cl, "%f,%f", &J.cockpit_yaw, &J.cockpit_pitch);
        static const bool kLevel = std::getenv("VIBE_COCKPIT_LEVEL") != nullptr;
        if (kLevel) {
            const float car_pitch = std::asin(glm::clamp(f.y / std::max(glm::length(f), 1e-3f), -1.0f, 1.0f));
            player_.yaw = std::atan2(f.x, -f.z) + J.cockpit_yaw;
            player_.pitch = glm::clamp(car_pitch * 0.85f + J.cockpit_pitch - 0.04f, -1.45f, 1.45f);
            J.view_roll = 0.0f;
        } else {
            const glm::mat3 R(glm::normalize(glm::vec3(B[0])), glm::normalize(glm::vec3(B[1])), glm::normalize(glm::vec3(B[2])));
            const glm::quat qc = glm::normalize(glm::quat_cast(R));
            // (2026-12-26, the owner: "onboard camera of car is very jerky": every bump of the body went into the picture. Now the
            //  driver has a neck: engine/driver_head.h. VIBE_COCKPIT_RAW=1: the body's own movement, as a comparison)
            static const bool kRaw = std::getenv("VIBE_COCKPIT_RAW") != nullptr;
            if (kRaw) { J.neck.set = false; J.neck.step(eye, qc, J.st.velocity, 1.0f, dt); } else J.neck.step(eye, qc, J.st.velocity + glm::cross(J.st.angular_velocity, eye - glm::vec3(B[3])), J.cam_tumble, dt);
            if (static const bool lc = std::getenv("VIBE_LOG_JEEP_CAM") != nullptr; lc) {
                static driver_head::Shake body, view;
                body.add(qc, dt); view.add(J.neck.q, dt);
                if (body.t > 1.0) { log::infof("[jeep] seat view: the body nods and rolls at %.2f deg/s, the view at %.2f; the eye %.1f cm from its place, %.0f km/h", body.rate(), view.rate(), double(glm::length(J.neck.p - eye)) * 100.0, double(speed) * 3.6); body.clear(); view.clear(); }
            }
            eye = J.neck.p;
            const glm::quat qv = J.neck.q * glm::angleAxis(-J.cockpit_yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(J.cockpit_pitch - 0.04f, glm::vec3(1.0f, 0.0f, 0.0f));
            const glm::vec3 vf = qv * glm::vec3(0.0f, 0.0f, -1.0f), vu = qv * glm::vec3(0.0f, 1.0f, 0.0f);
            player_.yaw = std::atan2(vf.x, -vf.z);
            player_.pitch = glm::clamp(std::asin(glm::clamp(vf.y, -1.0f, 1.0f)), -1.55f, 1.55f);
            // the roll: the body's up in the frame a level view of that yaw and pitch has
            const glm::vec3 lf = player_.forward();
            glm::vec3 lr = glm::cross(lf, glm::vec3(0.0f, 1.0f, 0.0f));
            lr = glm::length(lr) > 1e-4f ? glm::normalize(lr) : glm::vec3(std::cos(player_.yaw), 0.0f, std::sin(player_.yaw));
            const glm::vec3 lu = glm::cross(lr, lf);
            J.view_roll = std::atan2(glm::dot(vu, lr), glm::dot(vu, lu));
        }
        last_yaw = player_.yaw; last_pitch = player_.pitch;
        J.cam_yaw = car_yaw; J.orbit_yaw = J.orbit_pitch = 0.0f;
        J.cam_pos = eye; J.cam_init = true;
        player_.position = eye - (player_.eye_position() - player_.position);
        player_.velocity = J.st.velocity;
        player_.on_ground = true;
        prev_player_position_ = player_.position;
        return;
    }
    J.neck.set = false; J.view_roll = 0.0f;
    if (J.look_held) {
        J.orbit_yaw = std::remainder(J.orbit_yaw + d_yaw, 6.2831853f);
        J.orbit_pitch = glm::clamp(J.orbit_pitch + d_pitch, -0.9f, 0.55f);
    } else {
        J.orbit_yaw -= J.orbit_yaw * std::min(1.0f, dt * 7.0f);
        J.orbit_pitch -= J.orbit_pitch * std::min(1.0f, dt * 7.0f);
    }
    if (J.look_back) { J.orbit_yaw = 3.14159265f; J.orbit_pitch = 0.0f; }      // (the controller's look back, held: the view from in front, back at the road behind)
    // (it swings round after the car more slowly while the car tumbles)
    J.cam_yaw += std::remainder(car_yaw - J.cam_yaw, 6.2831853f) * std::min(1.0f, dt * glm::mix(4.5f, 1.2f, J.cam_tumble));
    // (VIBE_TEST_JEEP_ORBIT=<yaw>[,<pitch>][,<distance>][,<rad/s>[,<fixed>]]: the view held round the car, or going round it at a steady rate - tests.
    //  <fixed> 1: <yaw> is the world's, the view does not turn with the car (a slide seen from one side); 2: and it stays where the car was when
    //  the hook first ran (a doughnut seen from a place that stands still))
    int orbit_fixed = 0;
    if (static const char* ob = std::getenv("VIBE_TEST_JEEP_ORBIT"); ob) { float d = J.cam_dist, spin = 0.0f; static float turned = 0.0f; std::sscanf(ob, "%f,%f,%f,%f,%d", &J.orbit_yaw, &J.orbit_pitch, &d, &spin, &orbit_fixed); J.cam_dist = d; turned += spin * dt; J.orbit_yaw += turned; }
    // VIBE_TEST_JEEP_DRONE="[w]<frame>:<yaw>,<pitch>,<distance>[,<height>];<frame>:...": a drone that follows the driven car (video captures) -
    // the view round it (as VIBE_TEST_JEEP_ORBIT: yaw 0 behind the car, a pitch below 0 looks down on it) goes smoothly from each key to the next
    // (up to 8 keys); <height>: the pivot over the ground line (default 1.65 m; 0.5: by the wheels); w: the yaws are the world's - the view does
    // not turn with the car (a drone flying beside it on a straight course)
    float drone_h = -1.0f;
    static const char* drone = std::getenv("VIBE_TEST_JEEP_DRONE");      // VIBE_TEST_JEEP_DRONE="[w]<frame>:<yaw>,<pitch>,<distance>[,<height>];...": a drone that follows the driven car, from key to key (video captures)
    if (drone) {
        struct Key { float f, yaw, pitch, dist, h; };
        static const std::vector<Key> keys = [] {
            std::vector<Key> k;
            for (const char* q = drone + (*drone == 'w' ? 1 : 0); q && *q && k.size() < 8;) {
                Key e{ 0.0f, 0.0f, 0.0f, 8.0f, 1.65f };
                if (std::sscanf(q, "%f:%f,%f,%f,%f", &e.f, &e.yaw, &e.pitch, &e.dist, &e.h) >= 4) k.push_back(e);
                q = std::strchr(q, ';'); if (q) ++q;
            }
            return k;
        }();
        if (!keys.empty()) {
            size_t i = 0;
            while (i + 1 < keys.size() && float(frame_number_) >= keys[i + 1].f) ++i;
            const Key& k0 = keys[i]; const Key& k1 = keys[std::min(i + 1, keys.size() - 1)];
            const float u = glm::smoothstep(0.0f, 1.0f, glm::clamp((float(frame_number_) - k0.f) / std::max(k1.f - k0.f, 1.0f), 0.0f, 1.0f));
            J.orbit_yaw = glm::mix(k0.yaw, k1.yaw, u); J.orbit_pitch = glm::mix(k0.pitch, k1.pitch, u) - kPitch;
            J.cam_dist = glm::mix(k0.dist, k1.dist, u); drone_h = glm::mix(k0.h, k1.h, u);
            if (*drone == 'w') orbit_fixed = 1;
        }
    }
    if (showcase::active == showcase::Drive) {
        const auto view = showcase::angle();
        J.orbit_yaw = view.yaw;
        J.orbit_pitch = view.pitch - kPitch;
        J.cam_dist = view.radius;
        drone_h = view.pivot;
    }
    player_.yaw = (orbit_fixed ? 0.0f : J.cam_yaw) + J.orbit_yaw;
    player_.pitch = kPitch + J.orbit_pitch;
    last_yaw = player_.yaw; last_pitch = player_.pitch;
    const glm::vec3 look(std::sin(player_.yaw) * std::cos(player_.pitch), std::sin(player_.pitch), -std::cos(player_.yaw) * std::cos(player_.pitch));
    // (2026-11-23: nearer than the first 4.3 / 6.4 / 10.5; 2.7 / 3.3 / 4.0 was too near)
    static const float kDist[3] = { 3.6f, 4.6f, 5.8f }, kHighLow[3] = { 1.30f, 1.45f, 1.65f }, kHighNow[3] = { 1.65f, 1.80f, 2.00f };
    const float* kHigh = kCamLow ? kHighLow : kHighNow;
    const int vm = std::clamp(J.cam_mode, 0, 2);
    // (by the car's size: those distances are for a car - from a truck the view was almost inside
    //  its cab. Half its length and its height from its collision boxes: a car keeps its distance, a truck is
    //  much further back and higher up)
    float half_len = 0.0f, top = 0.0f;
    for (const auto& b : J.boxes) { half_len = std::max(half_len, std::abs(b.center.z) + b.half_extents.z); top = std::max(top, b.center.y + b.half_extents.y); }
    const float big = glm::clamp(1.0f + std::max(0.0f, half_len - 2.4f) * 0.9f, 1.0f, 3.0f);      // (cars to 2.4 m half length as before; the truck, 3.3 m, 1.8 x: 8.3 m back)
    const float lift = std::max(0.0f, top - 1.9f) * 0.9f;
    if (!std::getenv("VIBE_TEST_JEEP_ORBIT") && !drone && showcase::active != showcase::Drive) J.cam_dist += (kDist[vm] * big + 0.7f * J.boost_k - J.cam_dist) * std::min(1.0f, dt * 6.0f);      // (the boost: the view falls back 0.7 m as it comes in - 2026-12-03)
    J.cam_h += (kHigh[vm] + lift - J.cam_h) * std::min(1.0f, dt * 6.0f);
    if (drone_h >= 0.0f) J.cam_h = drone_h;
    const float dist = J.cam_dist + std::min(speed * 0.03f, 1.2f) + 0.9f * J.cam_tumble;      // (it drops back a little at speed, and while it tumbles)
    // (the pivot is the car's centre of mass, not its origin on the ground line: rolling over,
    //  the origin swings round the centre by a metre and the view swung with it)
    const glm::vec3 com(B * glm::vec4(0.0f, J.tune.com_height, 0.5f * (J.wheel_pos[0].z + J.wheel_pos[2].z), 1.0f));
    const glm::vec3 pivot = kCamOld ? glm::vec3(B[3]) + glm::vec3(0.0f, J.cam_h, 0.0f) : com + glm::vec3(0.0f, J.cam_h - J.tune.com_height, 0.0f);
    glm::vec3 want = pivot - look * dist;
    if (orbit_fixed == 2) { static const glm::vec3 stood = pivot; want = stood - look * J.cam_dist; }
    // (not under the ground, and not through a hill between it and the car: the ground along
    //  the line from the car to the view is looked at, and the view goes up over it)
    {
        const float wl = rt_.water_level;
        for (int k = 1; k <= 4; ++k) {
            const float s = float(k) / 4.0f;
            const glm::vec3 q = glm::mix(pivot, want, s);
            const float g = std::max(world_ground_height(q.x, q.z, wl, 7), wl) + 0.6f;
            if (q.y < g) want.y += (g - q.y) / s;
        }
    }
    const bool filmCut = showcase::active == showcase::Drive && (!J.cam_init || showcase::cut);
    if (!J.cam_init || filmCut) { J.cam_pos = want; J.cam_init = true; }
    // (the position follows stiffly: a lagging camera on a bumpy road makes one seasick.
    //  It first goes along with the car, then closes what is left: following alone it hung
    //  back by speed x a time that depends on the frame's length, so with uneven frames
    //  the car moved back and forth in the picture. While it tumbles it follows softly - the
    //  centre's own speed, and a slower closing.)
    if (!filmCut) {
        J.cam_pos += J.st.velocity * dt;          // (the body's velocity is its centre of mass's)
        J.cam_pos += (want - J.cam_pos) * (1.0f - std::exp(-dt * glm::mix(14.0f, 3.5f, J.cam_tumble)));
        const float g = std::max(world_ground_height(J.cam_pos.x, J.cam_pos.z, rt_.water_level, 7), rt_.water_level) + 0.45f;
        if (J.cam_pos.y < g) J.cam_pos.y = g;
    }
    if (showcase::active == showcase::Drive) {
        // Terrain clearance can lift a low orbit above the requested rail.
        // Reframe from the actual eye or the car drops out below the picture.
        const glm::vec3 aim = pivot - J.cam_pos;
        player_.yaw = last_yaw = std::atan2(aim.x, -aim.z);
        player_.pitch = last_pitch = std::atan2(aim.y, std::hypot(aim.x, aim.z));
    }
    // (VIBE_LOG_JEEP_CAM=1: how calmly the chase view moves - every 30 frames the most it turned in
    //  one frame and the most its place jumped in one frame beyond what the car's own motion explains)
    if (static const bool lc = std::getenv("VIBE_LOG_JEEP_CAM") != nullptr; lc) {
        static glm::vec3 last_p(0.0f), last_look(0.0f, 0.0f, -1.0f); static float turn_max = 0.0f, jump_max = 0.0f; static bool has = false;
        if (has) {
            turn_max = std::max(turn_max, glm::degrees(std::acos(glm::clamp(glm::dot(look, last_look), -1.0f, 1.0f))));
            jump_max = std::max(jump_max, glm::length((J.cam_pos - last_p) - J.st.velocity * dt));
        }
        last_p = J.cam_pos; last_look = look; has = true;
        if (frame_number_ % 30 == 0) {
            log::infof("[jeep] cam: tumble %.2f, up %.2f, most turn in a frame %.2f deg, most jump %.3f m, %.1f m/s", double(J.cam_tumble), double(B[1].y), double(turn_max), double(jump_max), double(speed));
            turn_max = jump_max = 0.0f;
        }
    }
    // (the boost: a small shake, a few centimetres, of the view - not of the aim)
    glm::vec3 shake(0.0f);
    if (J.boost_k > 0.01f) {
        const float t = float(frame_clock_s_);
        shake = glm::vec3(std::sin(t * 37.0f) + 0.6f * std::sin(t * 71.0f + 1.3f), std::sin(t * 43.0f + 0.7f) + 0.5f * std::sin(t * 83.0f), 0.0f) * (0.012f * J.boost_k * glm::smoothstep(8.0f, 30.0f, speed));
    }
    player_.position = J.cam_pos + shake - (player_.eye_position() - player_.position);
    // [marks2 2026-12-05] VIBE_TEST_JEEP_CAM_AT=<x>,<y>,<z>,<yaw>,<pitch>: while the car stands (after its test route), the view stands there (world, radians - tests: a whole lap's tyre marks from above)
    if (static const char* ca = std::getenv("VIBE_TEST_JEEP_CAM_AT"); ca && glm::length(J.st.velocity) < 0.3f && frame_number_ > 600) {
        float x = 0.0f, y = 0.0f, z = 0.0f, yw = 0.0f, pt = 0.0f;
        if (std::sscanf(ca, "%f,%f,%f,%f,%f", &x, &y, &z, &yw, &pt) == 5) {
            player_.yaw = yw; player_.pitch = pt;
            player_.position = glm::vec3(x, y, z) - (player_.eye_position() - player_.position);
        }
    }
    player_.velocity = J.st.velocity;
    player_.on_ground = true;
    prev_player_position_ = player_.position;
}

void VulkanEngine::jeep_hud() {
    if (!jeep_ || !jeep_->spawned || state_ != State::Playing || !hud_set().vehicle) return;   // (hud_mode.h)
    JeepState& J = *jeep_;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* fs = font_hud_ ? font_hud_ : ImGui::GetFont();      // (the look: ui/hud_style.h)
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    const float s = hud::scale(ds.y);
    if (J.driving) {
        // The speedometer: a dial with a needle, the speed in figures, the gear, the engine's
        // revs as a thin inner arc, and round the outside the turbo's tank.
        char buf[64];
        const float kmh = glm::length(J.st.velocity) * 3.6f;
        const float R = 108.0f * s;
        const ImVec2 c(ds.x - 34.0f * s - R - 22.0f * s, ds.y - R - 84.0f * s);       // (bottom right: the keys' line under it stays on the screen)
        const float a0 = 0.75f * 3.14159265f, a1 = 2.25f * 3.14159265f;      // (270 degrees, open at the bottom)
        const bool formula = northbank::is_formula(J.dir);
        const float vmax = formula ? 360.0f : J.tune.engine_max_rpm > 7000.0f ? 320.0f : 240.0f;
        auto arc = [&](float r, float f0, float f1, ImU32 col, float w) {
            if (f1 <= f0) return;
            dl->PathArcTo(c, r, a0 + (a1 - a0) * f0, a0 + (a1 - a0) * f1, 48);
            dl->PathStroke(col, 0, w);
        };
        dl->AddCircleFilled(c, R + 22.0f * s, hud::kPanel, 64);
        dl->AddCircle(c, R + 22.0f * s, hud::kLine, 64, 1.0f * s);
        arc(R, 0.0f, 1.0f, IM_COL32(255, 255, 255, 60), 3.0f * s);
        for (int v = 0; v <= int(vmax); v += 20) {
            const float a = a0 + (a1 - a0) * float(v) / vmax;
            const ImVec2 d(std::cos(a), std::sin(a));
            const bool big = v % 40 == 0;
            dl->AddLine(ImVec2(c.x + d.x * (R - (big ? 13.0f : 7.0f) * s), c.y + d.y * (R - (big ? 13.0f : 7.0f) * s)),
                        ImVec2(c.x + d.x * R, c.y + d.y * R), IM_COL32(255, 255, 255, big ? 230 : 130), (big ? 2.5f : 1.5f) * s);
            if (big) {
                std::snprintf(buf, sizeof buf, "%d", v);
                const ImVec2 ts = fs->CalcTextSizeA(15.0f * s, 1e9f, 0.0f, buf);
                dl->AddText(fs, 15.0f * s, ImVec2(c.x + d.x * (R - 30.0f * s) - ts.x * 0.5f, c.y + d.y * (R - 30.0f * s) - ts.y * 0.5f), IM_COL32(255, 255, 255, 190), buf);
            }
        }
        // revs (inner arc, red near the limit)
        const bool stopped=car_engine_health(J)<car_engine::kDead;
        const float rv = stopped ? 0.f:glm::clamp(J.st.rpm / std::max(J.tune.engine_max_rpm, 1.0f), 0.0f, 1.0f);
        arc(R - 48.0f * s, 0.0f, 1.0f, IM_COL32(255, 255, 255, 30), 4.0f * s);
        arc(R - 48.0f * s, 0.0f, rv, rv > 0.9f ? hud::kBad : IM_COL32(230, 233, 238, 200), 4.0f * s);
        // the turbo's tank (outer arc): soft white, bright while it is in use, grey while it has run dry
        if (!formula && !stopped) {
            arc(R + 13.0f * s, 0.0f, 1.0f, IM_COL32(255, 255, 255, 35), 7.0f * s);
            arc(R + 13.0f * s, 0.0f, J.turbo, J.turbo_dry ? IM_COL32(120, 124, 130, 180) : (J.boosting ? hud::kText : IM_COL32(190, 196, 205, 170)), 7.0f * s);
        }
        // the needle
        {
            const float a = a0 + (a1 - a0) * glm::clamp(kmh / vmax, 0.0f, 1.0f);
            const ImVec2 d(std::cos(a), std::sin(a));
            dl->AddLine(ImVec2(c.x - d.x * 14.0f * s, c.y - d.y * 14.0f * s), ImVec2(c.x + d.x * (R - 16.0f * s), c.y + d.y * (R - 16.0f * s)), hud::kBad, 3.0f * s);
            dl->AddCircleFilled(c, 7.0f * s, IM_COL32(230, 230, 230, 255), 20);
        }
        std::snprintf(buf, sizeof buf, "%.0f", double(kmh));
        ImVec2 ts = fs->CalcTextSizeA(40.0f * s, 1e9f, 0.0f, buf);
        dl->AddText(fs, 40.0f * s, ImVec2(c.x - ts.x * 0.5f, c.y + 26.0f * s), IM_COL32(255, 255, 255, 245), buf);
        ts = fs->CalcTextSizeA(15.0f * s, 1e9f, 0.0f, "km/h");
        dl->AddText(fs, 15.0f * s, ImVec2(c.x - ts.x * 0.5f, c.y + 66.0f * s), IM_COL32(255, 255, 255, 150), "km/h");
        std::snprintf(buf, sizeof buf, "%d", J.st.gear);
        const char* g = J.st.gear < 0 ? "R" : J.st.gear == 0 ? "N" : buf;
        ts = fs->CalcTextSizeA(26.0f * s, 1e9f, 0.0f, g);
        dl->AddText(fs, 26.0f * s, ImVec2(c.x - ts.x * 0.5f, c.y - 62.0f * s), hud::kText, g);
        if (formula) std::snprintf(buf, sizeof buf, "V12   %.0f RPM", double(rv * J.tune.engine_max_rpm));
        const auto* damage=cdmg_ ? cdmg_->car(J,false):nullptr;
        const auto warning=damage ? damage->running_gear.alert():car_engine::RunningGear::Alert{};
        const char* tl = stopped ? "ENGINE OUT" : warning.label ? warning.label : formula ? buf : J.turbo_dry ? "TURBO  recharging" : "TURBO";
        const auto tint=stopped || warning.urgent ? hud::kBad : warning.label ? hud::kMission : J.boosting ? hud::kText : hud::kMute;
        ts = fs->CalcTextSizeA(14.0f * s, 1e9f, 0.0f, tl);
        dl->AddText(fs, 14.0f * s, ImVec2(c.x - ts.x * 0.5f, c.y + R + 26.0f * s), tint, tl);
        auto cp = [&](game::CarAct a) { return std::string(pad_binding_name(input_.car_pad[static_cast<int>(a)])); };      // (the driver's pad table, game/pad_map.h)
        const std::string k = in_using_pad_
            ? cp(game::CarAct::Throttle) + "/" + cp(game::CarAct::Brake) + " drive   " + cp(game::CarAct::Handbrake) + " handbrake   " +
              (formula || stopped ? "" : cp(game::CarAct::Boost) + " turbo   ") +
              cp(game::CarAct::Lights) + " lights   " + cp(game::CarAct::Camera) + " view   " + cp(game::CarAct::LookBack) + " look back   " + cp(game::CarAct::Exit) + " out"
            : bind_label(Action::Use) + (formula || stopped ? " out   " : " out   Shift turbo   ") + "L lights   MMB view";
        ts = fs->CalcTextSizeA(16.0f * s, 1e9f, 0.0f, k.c_str());
        dl->AddText(fs, 15.0f * s, ImVec2(std::min(c.x - ts.x * 0.47f, ds.x - ts.x - 12.0f * s), c.y + R + 46.0f * s), IM_COL32(255, 255, 255, 140), k.c_str());      // (kept on the screen: the controller's line is long)
        return;
    }
    if (!globe::current().home) return;
    if (ar_vehicle_.mode != car_access::Mode::None || jeep_ride_ >= 0) return;
    // Keep the normal HUD light. Only search traffic when using the key or
    // choosing between an existing fleet prompt and a closer car.
    for (const JeepState* c : jeep_all_) {
        if (!c->posed || car_reach(*c,player_.eye_position()) >= car_access::kReach) continue;
        const auto mode = nearby_car().mode;
        using car_access::Mode;
        if (mode == Mode::Hackable) hud::key_prompt(dl,fs,s,ds.x*.5f,ds.y*.62f,"`","AR HACK");
        else if (mode == Mode::Open || mode == Mode::Passenger)
            hud::key_prompt(dl,fs,s,ds.x*.5f,ds.y*.62f,bind_label(Action::Use).c_str(),mode == Mode::Passenger ? "RIDE" : "DRIVE");
        return;
    }
    if (const auto t = parked_access(player_.eye_position()); t.within() && t.mode == car_access::Mode::Open && nearby_car().mode == t.mode)
        hud::key_prompt(dl,fs,s,ds.x*.5f,ds.y*.62f,bind_label(Action::Use).c_str(),"DRIVE");
}

// For the ray-tracing structure's signature: the jeep's place, to a quarter of a metre.
uint64_t VulkanEngine::jeep_signature() const {
    uint64_t h = 1469598103934665603ull;
    h = (h ^ car_damage_signature()) * 1099511628211ull;      // (a car's meshes were bent: car_damage.cpp)
    for (const JeepState* c : jeep_all_) {
        if (!c->posed) continue;
        const glm::mat4& B = c->st.body;
        for (float v : { B[3].x * 16.0f, B[3].y * 16.0f, B[3].z * 16.0f, B[0].x * 64.0f, B[2].x * 64.0f, B[1].y * 64.0f, c->st.steer * 32.0f })
            h = (h ^ uint64_t(int64_t(hash_f(v)))) * 1099511628211ull;
    }
    for (const NpcCar& c : npc_cars_) {
        if (c.agent < 0) continue;
        const glm::mat4& B = c.car->st.body;
        for (float v : { B[3].x * 16.0f, B[3].y * 16.0f, B[3].z * 16.0f, B[0].x * 64.0f, B[2].x * 64.0f, float(c.agent) })
            h = (h ^ uint64_t(int64_t(hash_f(v)))) * 1099511628211ull;
    }
    return h;
}

// Tyre marks and smoke: where a tyre slides over the ground - sideways in a drift, or spinning
// or locked along it - it lays rubber on a hard surface and throws up smoke (dust off-road).
void VulkanEngine::jeep_marks(JeepState& J, float dt) {
    if (dt <= 0.0f) return;
    const glm::mat4& B = J.st.body;
    const glm::vec3 up = glm::normalize(glm::vec3(B[1]));
    const glm::vec3 com(B * glm::vec4(0.0f, J.tune.com_height, 0.0f, 1.0f));
    J.squeal = 0.0f;
    const bool own_tread = &J==jeep_ && J.driving && cars_x_;
    if (own_tread) for (auto& axle : cars_x_->tread) axle.contact={};
    // (a burnout: the rear tyres spin on the spot - thick smoke that hangs, three times as much, bigger puffs)
    const bool burn = J.burnout && J.driving;
    const auto* damage = cdmg_ ? cdmg_->car(J, false) : nullptr;
    const auto* pieces = damage && damage->model ? &damage->model->pieces : nullptr;
    if (!pieces && cdmg_) {  // A clean car can still have wider tyres on the rear axle.
        auto model = cdmg_->models.find(J.dir);
        if (model != cdmg_->models.end() && model->second) pieces = &model->second->pieces;
    }
    const float water = env_ ? std::clamp(std::max(env_->wet, env_->rain * 1.5f), 0.f, 1.f) : 0.f;
    for (int w = 0; w < 4; ++w) {
        const glm::vec3 c(J.st.wheel[w][3]);
        const glm::vec3 axle = glm::normalize(glm::vec3(J.st.wheel[w][0]));
        const glm::vec3 fw = glm::normalize(glm::cross(up, axle));
        const glm::vec3 v = J.st.velocity + glm::cross(J.st.angular_velocity, c - com);
        const float v_lat = std::abs(glm::dot(v, axle)), v_long = std::abs(glm::dot(v, fw));
        const float radius=rolling_radius(J.st,w,J.wheel_radius);
        const float slip = std::abs(std::abs(J.st.wheel_spin[w]) * radius - v_long);
        float k = 0.0f;
        // (sideways: by the tyre's slip ANGLE - past where it grips best, 8 degrees - and not
        //  by sideways speed alone: at 100 km/h a tyre cornering well inside its grip already
        //  moves 2 - 3 m/s sideways, and every turn of the wheel at speed drew marks and smoke)
        const float ang = std::atan2(v_lat, std::max(v_long, 2.5f));
        if (J.st.wheel_contact[w]) k = std::max(glm::smoothstep(0.19f, 0.34f, ang) * glm::smoothstep(1.2f, 2.5f, v_lat), glm::smoothstep(2.2f, 7.0f, slip));
        J.tyre_scrub[w] = k;
        const glm::vec3 g = c - up * (radius - 0.035f);
        const bool hard = !highway::on_dirt(g.x,g.z) &&
                          paved_contact(g,world_ground_height(g.x,g.z,rt_.water_level,9));
        if (own_tread && J.st.wheel_contact[w]) {
            const auto rubber=tyre::Scrub::contact(hard && J.surf_kind[w]==0,ang,v_lat,v_long,
                                                   std::abs(J.st.wheel_spin[w])*radius);
            J.squeal=std::max(J.squeal,rubber.squeal);
            cars_x_->tread[w/2].contact.include(rubber);
        }
        // Tyre deposits use signed slip. Leave the sound, smoke and terrain
        // response on their own curves. Wet pavement takes less rubber.
        const bool present = !damage || !(damage->st.lost & (1u << (car_damage::kWheelBit + w)));
        const float width = pieces ? pieces->tyre_width(w) : J.wheel_width;
        const glm::vec3 halfAxle = axle * (.48f * width);
        const float mark = present && J.st.wheel_contact[w]
            ? tyre_mark::deposit(ang, v_lat, glm::dot(v, fw), J.st.wheel_spin[w] * radius)
              * (hard ? 1.f - .58f * water : 1.f) : 0.f;
        gpu_decal_tyre(&J, w, g, halfAxle, up, mark, hard);
        // Keep the forward renderer's strip history ready for a live settings change.
        auto& M = J.marks[w];
        if (!M.empty() && M.back().a > 0.f && glm::distance(M.back().p, g) > tyre_mark::kMaxStep)
            M.push_back({ M.back().p, M.back().side, 0.f });
        if (mark >= .055f && hard) {
            if (M.empty() || M.back().a <= 0.f || glm::distance(M.back().p, g) > .3f)
                M.push_back({ g, halfAxle, mark });
        } else if (!M.empty() && M.back().a > 0.f) M.push_back({ g, halfAxle, 0.f });
        if (M.size() > 700) M.erase(M.begin(), M.begin() + 150);
        // (DUST OFF THE WHEELS on unmade ground - 2026-12-04: car_tyre_smoke puts it into the smoke volume, one fluid with the tyre
        //  smoke, as its own heavy tan kind; GPU particles only where the volume does not reach or is off)
        car_tyre_smoke(J, w, g, axle, up, v, dt, hard);       // (burnt rubber by the tyre's heat, as GPU particles: car_smoke.cpp; the puffs below only without them)
        if (k > 0.22f && !gpup::on()) {
            J.puff_acc += dt * k * (hard ? 22.0f : 16.0f) * (burn && w >= 2 ? 3.0f : 1.0f);
            while (J.puff_acc >= 1.0f) {
                J.puff_acc -= 1.0f;
                if (J.puffs.size() >= (burn ? 480u : 220u)) break;
                JeepState::Puff p;
                p.p = g + up * 0.12f + glm::vec3(rnd01() - 0.5f, 0.0f, rnd01() - 0.5f) * 0.25f;
                p.v = v * 0.18f + glm::vec3(rnd01() - 0.5f, 0.9f + rnd01() * 0.8f, rnd01() - 0.5f) * 0.9f;
                p.v += axle * ((J.wheel_pos[w].x < 0.0f ? -1.0f : 1.0f) * (glm::dot(axle, glm::vec3(B[0])) < 0.0f ? -1.0f : 1.0f) * (0.7f + 0.8f * rnd01()));      // (thrown out from under the car, to its side)
                p.age = 0.0f; p.life = (hard ? 1.9f : 1.2f) * (0.7f + 0.6f * rnd01());
                p.size = 0.28f + 0.2f * rnd01(); p.seed = rnd01() * 40.0f;
                p.bright = hard ? 1.0f : 0.62f;
                if (burn && w >= 2) { p.life *= 1.7f; p.size += 0.15f; p.v.y += 0.35f; }
                J.puffs.push_back(p);
            }
        }
    }
    // SMOKE STAYS OUTSIDE THE CAR. A puff grows to a metre and more and drifts; the body is in
    // its way. One that would be inside the body's box (between the wheels' outer faces, nose to
    // tail, floor to roof) is put out at the nearer side and loses its speed towards the car.
    const glm::mat4 Binv = glm::inverse(B);
    float hx, z0, z1; J.body_box(hx, z0, z1);
    for (auto& p : J.puffs) {
        if (p.engine) continue;                  // (the bonnet's smoke rises from the car itself)
        const glm::vec3 l(Binv * glm::vec4(p.p, 1.0f));
        if (std::abs(l.x) >= hx || l.z <= z0 || l.z >= z1 || l.y >= 2.1f || l.y < 0.0f) continue;
        const float side = l.x < 0.0f ? -1.0f : 1.0f;
        const glm::vec3 out = glm::normalize(glm::vec3(B[0])) * side;
        p.p += out * (hx - std::abs(l.x));
        const float in = glm::dot(p.v - J.st.velocity, -out);
        if (in > 0.0f) p.v += out * in;
    }
    // (the puffs age, drift and go in jeep_after_sim, for every car every frame - not here)
}

// A car's beam: the lit car nearest the camera (one beam at a time, like the torch).
// THE AIRCRAFT'S LANDING LIGHT (L while flying: pilot.cpp): the same kind of light as a car's head
// lights and through the same slot - a cone from under the nose, aimed a little down, narrower
// and reaching further (a landing light is a spot of some hundred thousand candela). Against
// the day it is weighed as the car's is.
bool VulkanEngine::pilot_landing_light(glm::vec4& pos, glm::vec4& dir, glm::vec4& col) const {
    if (!pilot_lights_ || !pilot_id_ || !spacejet_) return false;
    const SpacejetFlight* f = nullptr;
    for (const auto& o : spacejet_->flights) if (o.pilot == 1 && !o.dead) { f = &o; break; }
    if (!f) return false;
    const float S = spacejet_->base_scale * f->scale;
    const glm::vec3 fw = glm::normalize(f->fwd), up = glm::normalize(f->up);
    const float sun_deg = env_->sun_elev > -999.0f ? env_->sun_elev : rt_.sun_pitch_deg;
    const float k = std::min(1.0f, 14.0f / daylight_lux(sun_deg, env_->cloud_direct));
    if (k < 2e-4f) return false;
    pos = glm::vec4(f->pos + fw * (4.2f * S) - up * (0.55f * S), 600.0f);
    dir = glm::vec4(glm::normalize(fw - up * 0.07f), std::cos(glm::radians(16.0f)));
    col = glm::vec4(glm::vec3(1.0f, 0.97f, 0.92f) * (140.0f * k), std::cos(glm::radians(7.0f)));
    return true;
}
// ... and its navigation lights, as glow lights (descriptors.cpp, with the exhausts'): pairs of
// (position, reach) and (colour, 0).
void VulkanEngine::pilot_nav_lights(std::vector<glm::vec4>& out) const {
    if (!pilot_lights_ || !pilot_id_ || !spacejet_) return;
    for (const auto& f : spacejet_->flights) {
        if (f.pilot != 1 || f.dead) continue;
        const float S = spacejet_->base_scale * f.scale;
        const glm::vec3 fw = glm::normalize(f.fwd), up = glm::normalize(f.up), rt = glm::normalize(glm::cross(fw, up));
        const struct { glm::vec3 p, c; } L[3] = {
            { f.pos - rt * (2.7f * S) - fw * (1.2f * S), glm::vec3(1.0f, 0.06f, 0.04f) },
            { f.pos + rt * (2.7f * S) - fw * (1.2f * S), glm::vec3(0.05f, 1.0f, 0.20f) },
            { f.pos - fw * (5.6f * S) + up * (0.5f * S), glm::vec3(1.0f, 1.0f, 1.0f) } };
        for (const auto& l : L) { out.push_back(glm::vec4(l.p, 5.0f)); out.push_back(glm::vec4(l.c * 0.9f, 0.0f)); }
    }
}

bool VulkanEngine::jeep_headlights(glm::vec4& pos, glm::vec4& dir, glm::vec4& col) const {

    if (!globe::current().home) return false;
    const JeepState* best = nullptr; float bd = 350.0f;
    for (const JeepState* c : jeep_all_) {
        if (!c->posed || !c->lights_on || !c->head_power()) continue;
        const float d = glm::distance(glm::vec3(c->st.body[3]), player_.eye_position()) - (c == jeep_ && c->driving ? 1000.0f : 0.0f);
        if (d < bd) { bd = d; best = c; }
    }
    if (!best) return false;
    const glm::mat4& B = best->st.body;
    const glm::vec3 f = -glm::normalize(glm::vec3(B[2])), up = glm::normalize(glm::vec3(B[1]));
    const glm::vec3 p = glm::vec3(B * glm::vec4(best->beam_origin(), 1.0f)) + f * 0.12f;
    // Dipped: aimed a little down, wide and flat - the shape is the shader's (scene_ubo.glsl
    // car_beam_pattern: a sharp cut-off just under the horizon, a wide spread, the brightest
    // part just under the cut), asked for by col.w > 1.5.
    pos = glm::vec4(p, 270.0f);        // (was 95 m: the road was dark a few car lengths ahead)
    dir = glm::vec4(glm::normalize(f - up * 0.030f), std::cos(glm::radians(40.0f)));
    // HOW BRIGHT AGAINST THE DAY (2026-11-27: "car lights during the day are way too bright, it
    // lights the entire grass field"). A dipped beam puts some tens of lux on the road ahead;
    // the sun and sky put 400 lux on the ground at sunset and up to 100,000 at noon. The beam's
    // strength here (52) is the one that looks right at night, where the eye is adapted to a
    // few lux; against the day it is that times (a few lux / the day's lux): at noon about a
    // ten-thousandth - not seen on the ground at all, as by day; at sunset a hundredth; in the
    // dusk it comes up to full. VIBE_CAR_BEAM_DAY=1: as before (full strength by day too).
    static const bool kOld = std::getenv("VIBE_CAR_BEAM_DAY") != nullptr;
    const float sun_deg = env_->sun_elev > -999.0f ? env_->sun_elev : rt_.sun_pitch_deg;
    const float k = kOld ? 1.0f : std::min(1.0f, 5.0f / daylight_lux(sun_deg, env_->cloud_direct));
    if (k < 2e-4f) return false;       // (nothing that would show: the slot is the torch's again)
    col = glm::vec4(glm::vec3(1.0f, 0.96f, 0.88f) * (52.0f * k * best->head_power()), kOld ? std::cos(glm::radians(13.0f)) : 2.0f);
    if (kOld) dir.w = std::cos(glm::radians(34.0f));
    return true;
}

// Hot air behind running cars (lens_fx.cpp: the heat shimmer): one source a car, at the tail
// low down, stronger the harder the engine works. Returns whether the camera is in a car's
// cabin (the driver's nearest view: no rain on the lens there).
bool VulkanEngine::jeep_heat_sources(std::vector<glm::vec4>& out, glm::vec3 eye) const {
    if (!globe::current().home) return false;
    auto add = [&](const JeepState* c) {
        if (!c || !c->posed || !c->snd_running) return;
        const glm::mat4& B = c->st.body;
        const glm::vec3 tail = 0.5f * (c->tail[0] + c->tail[1]);
        const glm::vec3 p = glm::vec3(B * glm::vec4(c->tail[1].x * 0.55f, 0.42f, tail.z + 0.35f, 1.0f));
        if (glm::distance(p, eye) > 70.0f) return;
        const float rpm = glm::clamp(c->snd_rpm / std::max(c->tune.engine_max_rpm, 1000.0f), 0.0f, 1.0f);
        // (2026-12-03, "the exhaust is a bit too much, specially when driving and behind it": it was 0.55 + 0.9 rpm + 0.5 load at any
        //  speed. Now faint at idle, by the load, and torn away by the car's own wake as it moves - engine/car_smoke.h exhaust_step)
        (void)rpm;
        const float k = car_exhaust_shimmer(c);
        if (k < 0.04f) return;
        out.push_back(glm::vec4(p + glm::vec3(0.0f, 0.25f, 0.0f), 0.55f));
        out.push_back(glm::vec4(k, 1.6f, 2.0f, 9.0f));
    };
    for (const JeepState* c : jeep_all_) add(c);
    for (const NpcCar& nc : npc_cars_)
        if (nc.agent >= 0 && std::find(jeep_all_.begin(), jeep_all_.end(), nc.car) == jeep_all_.end()) add(nc.car);
    return jeep_ && jeep_->driving && jeep_->cam_mode == 3;       // (2026-11-27: the seat view; the near chase view was taken for the cabin before there was one)
}

// ---------------------------------------------------------------------------------------
// CAR SOUND. Every car that runs has an engine (audio.h "ENGINES"; the loops come out of
// an engine simulation - docs/ARCHITECTURE.md "Car sound"): the jeep a flat four, the sports
// car a flat-plane V8 to 9000, the saloon a quiet four-cylinder, the pickup a V6. The player's car, the
// NPC engine's traffic and the cars other players drive: the nearest kVoices of them that can
// be heard sound.
//   speed of the engine: the driven car's own (the physics); any other car's from its road
//     speed through its gears, changed by the rule the driven car's box has
//     (VehicleDesc::shift_up_rpm / shift_down_rpm: each kind of car its own).
//   load: the driver's throttle; another car's from how it gains or loses speed.
//   where it is heard from: the spatialiser's (audio.h "SOUND IN SPACE", sound_space.h) -
//     quieter and duller with the distance down to silence, Doppler, the side it is on, a hill
//     or a wall in the way, the echo of the surroundings. This function only says where each
//     car is, how fast it goes and how loud its engine is beside it.
//   in the cabin (the driver's nearest view): the own engine through 2.4 kHz, everything
//     outside through 1.4 kHz and at less than half (sound_env.cpp: Space::outside_*).
void VulkanEngine::car_audio_tick(float dt) {
    if (!audio_ || !audio_->ok() || dt <= 0.0f) return;
    constexpr size_t kVoices = 8;           // cars heard at once (one that is let go fades out first: a few more may sound meanwhile)
    // What a car is as a source (sound_space.h): full loudness within about 6 m; from outside
    // its top end is gone already beside it (exhaust and body, not the intake the driver hears).
    constexpr sound_space::Shape kCarShape{ 6.0f, 4500.0f };
    // VIBE_LOG_SOUND_CURVE=1: the curves as a table (the one in docs/ARCHITECTURE.md "Sound in space").
    if (static bool told = false; !told && std::getenv("VIBE_LOG_SOUND_CURVE")) {
        told = true;
        for (float d : { 0.0f, 3.0f, 6.0f, 12.0f, 25.0f, 50.0f, 75.0f, 100.0f, 150.0f, 200.0f, 250.0f, 300.0f, 350.0f, 400.0f, 430.0f, 450.0f }) {
            const float g = sound_space::gain(d, kCarShape.ref_m);
            log::infof("[sound-space] curve at %3.0f m: gain %.5f (%6.1f dB), low-pass %4.0f Hz, reverb share %.4f (%6.1f dB); a car passing at 30 m/s there: Doppler %.3f coming, %.3f going", double(d), double(g),
                       g > 0.0f ? 20.0 * std::log10(double(g)) : -999.0, double(sound_space::cutoff_hz(d, kCarShape.top_hz)), double(sound_space::send(g)),
                       g > 0.0f ? 20.0 * std::log10(double(sound_space::send(g))) : -999.0, double(sound_space::doppler(30.0f, 0.0f, d)), double(sound_space::doppler(-30.0f, 0.0f, d)));
        }
    }
    static const float kGain = std::getenv("VIBE_CAR_SOUND_GAIN") ? float(std::atof(std::getenv("VIBE_CAR_SOUND_GAIN"))) : 1.0f;
    static const bool off = std::getenv("VIBE_NO_CAR_SOUND") != nullptr;
    const glm::vec3 eye = player_.eye_position();
    {   // the listener's own speed (Doppler): the camera's, smoothed
        const glm::vec3 v = car_ear_has_ ? (eye - car_ear_last_) / dt : glm::vec3(0.0f);
        car_ear_vel_ += ((glm::length(v) < 150.0f ? v : glm::vec3(0.0f)) - car_ear_vel_) * std::min(1.0f, dt * 6.0f);
        car_ear_last_ = eye; car_ear_has_ = true;
        audio_->set_listener_velocity(car_ear_vel_);
    }
    struct Cand { JeepState* J; float d; bool wanted = true; float rank = 0.0f; const NpcCar* npc = nullptr; };
    std::vector<Cand> cand;
    const bool home = globe::current().home;
    const bool cabin = jeep_ && jeep_->driving && jeep_->cam_mode == 3;      // (the view from the driver's seat)
    { CPU_SCOPE("+ca-env"); sound_env_tick(dt, cabin); }
    // THE DRIVEN CAR'S VOICE (2026-12-12, engine/car_voice.h): the rules step once a frame for the car the
    // player drives - and go on for it after he gets out, until its engine has run down. What they say is
    // given to its live engine (WorldSound::engine_update's `own`).
    JeepState* own_car = nullptr;
    if (cars_x_) {
        CarTrafficState& X = *cars_x_;
        if (jeep_ && jeep_->driving && X.own_car != jeep_) { X.own_car = jeep_; X.own_eng = car_voice::OwnEngine(); }
        if (X.own_car && std::find(jeep_all_.begin(), jeep_all_.end(), X.own_car) == jeep_all_.end()) X.own_car = nullptr;
        X.own_ctl_on = false;
        if (X.own_car && !X.own_car->tune.electric && home && !off) {
            JeepState& O = *X.own_car;
            const bool at_wheel = O.driving && &O == jeep_;
            const std::string kind = O.dir.substr(O.dir.find_last_of("/\\") + 1);
            const car_voice::Kind k = car_voice::kind_of(kind.c_str(), O.tune.engine_idle_rpm, O.tune.engine_max_rpm, O.tune.shift_time);
            car_voice::In vin;
            if (at_wheel && O.snd_set == -2) O.snd_set = world_sound_->engine_set_load(northbank::sound_set(kind));
            // (the start waits until its live engine runs - else the starter and the catch are missed: a car the player
            //  was not near enough to warm takes about a second; at most 3 s, then it starts on whatever plays)
            if (at_wheel && X.own_eng.phase() == car_voice::OwnEngine::Off && O.snd_set >= 0 && !world_sound_->live_ready(O.snd_set) && X.own_wait < 3.0f) {
                world_sound_->engine_prewarm(O.snd_set); X.own_wait += dt;
            } else if (X.own_eng.phase() != car_voice::OwnEngine::Off) X.own_wait = 0.0f;
            const bool may_start = !(at_wheel && X.own_eng.phase() == car_voice::OwnEngine::Off && O.snd_set >= 0 && !world_sound_->live_ready(O.snd_set) && X.own_wait < 3.0f);
            vin.boosting = O.boosting;
            vin.clutch = O.st.clutch; vin.shaft_load = O.st.shaft_load; vin.shifting = O.st.shifting;
            vin.dt = dt; vin.on = at_wheel && car_engine_health(O) >= .08f && (may_start || X.own_eng.phase() != car_voice::OwnEngine::Off); vin.rpm = O.st.rpm; vin.pedal = std::clamp(O.throttle_in, 0.0f, 1.0f); vin.gear = O.st.gear;
            const car_voice::Out vo = X.own_eng.step(k, vin);
            if (vo.audible) {
                LiveEngine::Control& C = X.own_ctl;
                C.rpm = vo.rpm; C.throttle = vo.throttle; C.spark = vo.spark; C.limiter = vo.limiter; C.starter = vo.starter;
                C.clutch = vin.clutch; C.shaft_load = vin.shaft_load;
                C.spool = vo.spool; C.gate = vo.gate; C.gear = O.st.gear;
                // The driven axle can spin faster than the car is travelling.
                const float* spin = &O.st.wheel_spin[0];
                C.wheel_hz = std::abs(glm::mix(spin[2]+spin[3],spin[0]+spin[1],O.burnout ? 0.f : O.tune.front_drive))/(4.f*3.14159265f);
                C.final_drive = O.tune.final_drive;
                C.pops = vo.pops; C.boost = vo.boost; C.blowoff = vo.blowoff; C.cabin = at_wheel && cabin ? 1.0f : 0.0f;
                X.own_ctl_on = true;
                own_car = &O;
            }
            // VIBE_LOG_OWN_ENGINE=1: ten lines a second of what the rules say (and where in VIBE_AUDIO_RECORD's file that is)
            if (static const bool lg = std::getenv("VIBE_LOG_OWN_ENGINE") != nullptr; lg && vo.audible && (X.own_log -= dt) <= 0.0f) {      // VIBE_LOG_OWN_ENGINE=1: the driven car's engine rules ten times a second (phase, gear, rpm, spark, limiter, pops, boost, cabin) with the recording's sample
                X.own_log = 0.1f;
                log::infof("[own-engine] %s phase %d (%.2f s), gear %d, physics %.0f rpm -> %.0f rpm, pedal %.2f -> throttle %.2f, spark %d, limiter %d, starter %.2f, pops %.2f, boost %.2f, cabin %.0f, %.1f km/h, clutch %.2f, shaft %+.2f, played %llu",
                           kind.c_str(), int(X.own_eng.phase()), double(X.own_eng.phase_time()), O.st.gear, double(O.st.rpm), double(vo.rpm), double(vin.pedal), double(vo.throttle), int(vo.spark), int(vo.limiter),
                           double(vo.starter), double(vo.pops), double(vo.boost), double(X.own_ctl.cabin), double(glm::length(O.st.velocity) * 3.6f), double(vin.clutch), double(vin.shaft_load), static_cast<unsigned long long>(AudioEngine::played_frames()));
            }
        }
    }
    if (home && !off) {
        for (JeepState* c : jeep_all_) {
            c->snd_running = c->posed && (c->driving || (c->net_owner && c->net_driven) || c == own_car);
            if (c->snd_running) cand.push_back({ c, c->driving || c == own_car ? 0.0f : glm::distance(glm::vec3(c->st.body[3]), eye) });
        }
        for (NpcCar& nc : npc_cars_)
            if (nc.agent >= 0 && nc.car->posed && nc.car->snd_running) cand.push_back({ nc.car, glm::distance(glm::vec3(nc.car->st.body[3]), eye), true, 0.0f, &nc });
    }
    // THE PLAYER'S OWN VEHICLE IS ALWAYS SIMULATED LIVE (engine/live_engine.h), never its loops.
    // So that its engine already runs when the player takes the wheel, the engines of the cars
    // within 40 m of the player are warmed (one a kind; warmed, an engine's thread rests).
    if (home && !off)
        for (int pass = 0; pass < 2; ++pass) for (JeepState* c : jeep_all_) {       // (the driven car's first: its script is compiled before the others')
            if (c->tune.electric || !c->posed || c->driving != (pass == 0) || (!c->driving && glm::distance(glm::vec3(c->st.body[3]), eye) > 40.0f)) continue;
            if (c->snd_set == -2) c->snd_set = world_sound_->engine_set_load(northbank::sound_set(c->dir));
            if (c->snd_set >= 0) world_sound_->engine_prewarm(c->snd_set);
        }
    // The nearest kVoices that can be heard at all. A car that has a voice counts as a little
    // nearer than it is: two cars equally far do not take the last voice from each other in turn.
    for (Cand& c : cand) c.rank = c.d * (car_voices_.count(c.J) ? 0.85f : 1.0f);
    std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.rank < b.rank; });
    // (heard at all: the distance alone leaves it above the floor - twice the floor to be given a voice)
    cand.erase(std::remove_if(cand.begin(), cand.end(), [&](const Cand& c) {
        return sound_space::gain(c.d, kCarShape.ref_m) < (car_voices_.count(c.J) ? 1.0f : 2.0f) * sound_space::kFloor; }), cand.end());
    if (cand.size() > kVoices) cand.resize(kVoices);
    // NOTHING STOPS AT ONCE. A voice whose car is no longer one of the heard (it parked and
    // switched off, a nearer car took its place, it left the reach) is turned down to nothing
    // first (the spatialiser follows its loudness down) and only then let go, once it is under
    // the floor and not mixed any more: a voice cut while it sounds is a click and a hole in
    // the traffic's noise.
    for (auto it = car_voices_.begin(); it != car_voices_.end();) {
        bool keep = false;
        for (const Cand& c : cand) if (c.J == it->first) { keep = true; break; }
        if (keep) { ++it; continue; }
        if (it->first->snd_vol < sound_space::kFloor || !home || off || car_voices_.size() > kVoices + 6) { it->first->snd_vol = 0.0f; world_sound_->engine_stop(it->second);
            if (auto rt = g_roll.find(it->first); rt != g_roll.end()) { world_sound_->source_stop(rt->second); g_roll.erase(rt); }       // (and its tyres)
            it = car_voices_.erase(it); continue; }
        cand.push_back({ it->first, glm::distance(glm::vec3(it->first->st.body[3]), eye), false });
        ++it;
    }
    // Of the others, the nearest three within 150 m are simulated live as well (kept to 200 m;
    // world_sound.h decides whether an engine is to be had), the rest play their loops.
    float nearby=0;
    if (jeep_ && jeep_->driving) for (const Cand& c:cand)
        if (c.wanted && c.J!=jeep_ && c.J->net_owner==cage_car::RaceField::local_owner)
            nearby+=1.f-glm::smoothstep(7.f,32.f,c.d);
    const float field_gain=car_voice::field_gain(nearby);
    int live_left = 3;
    for (const Cand& c : cand) {
        JeepState& J = *c.J;
        const bool electric = J.tune.electric;
        if (!electric) {
            if (J.snd_set == -2) J.snd_set = world_sound_->engine_set_load(northbank::sound_set(J.dir));
            if (J.snd_set < 0) continue;
        }
        auto it = car_voices_.find(&J);
        if (it == car_voices_.end()) {
            const uint32_t h = electric ? world_sound_->electric_start(J.dir == "assets/storm", kCarShape)
                                        : world_sound_->engine_start(J.snd_set, kCarShape);
            if (!h) continue;
            it = car_voices_.emplace(&J, h).first;
            J.snd_has_last = false; J.snd_rpm = electric ? 0.f : 900.0f; J.snd_load = 0.0f; J.snd_vol = 0.0f; J.snd_far = false;
        }
        const bool opponent=J.net_owner==cage_car::RaceField::local_owner && !J.driving;
        const bool has_drive=(electric && J.driving) || (opponent && J.st.clutch>=0 && J.st.rpm>0);
        const bool rear_motor = J.tune.rear_engine;
        const float bay_z = rear_motor ? J.wheel_pos[2].z-.3f : J.wheel_pos[0].z;
        const glm::vec3 pos = glm::vec3(J.st.body * glm::vec4(0, .7f, bay_z, 1));
        const glm::vec3 tail = glm::vec3(J.st.body * glm::vec4(-.38f,.34f,J.wheel_pos[2].z+.62f,1));
        const glm::vec3 intake = glm::vec3(J.st.body * glm::vec4(.45f,.85f,bay_z-.32f,1));
        // How fast it goes. A car of the NPC engine: the speed the NPC engine drives it at, along
        // its nose - exact. (From where it was a frame ago, as for the others, its speed came out
        // up to a quarter wrong for a frame now and then: heard as a flutter in the engine's
        // note and in the Doppler shift.)
        glm::vec3 vel_now = J.snd_has_last ? (pos - J.snd_last) / dt : glm::vec3(0.0f);
        if (c.npc) vel_now = -glm::normalize(glm::vec3(J.st.body[2])) * c.npc->last_speed;
        if (has_drive) vel_now=J.st.velocity;
        const float sp_prev = glm::length(J.snd_vel);
        J.snd_vel += ((glm::length(vel_now) < 120.0f ? vel_now : glm::vec3(0.0f)) - J.snd_vel) * std::min(1.0f, dt * 8.0f);
        J.snd_last = pos; J.snd_has_last = true;
        const float sp = glm::length(J.snd_vel), limit = std::max(J.tune.engine_max_rpm, 1000.0f);
        float rpm_t, load_t;
        const bool voiced = &J == own_car && cars_x_ && cars_x_->own_ctl_on;       // (the driven car's voice: car_voice.h says its rpm and throttle)
        if (voiced) {
            rpm_t = cars_x_->own_ctl.rpm;
            load_t = cars_x_->own_ctl.throttle;
        } else if (has_drive) {
            // The local electric motor and race opponents have real shaft
            // speeds. Wheelspin can decouple RPM from road speed.
            rpm_t=J.st.rpm;
            load_t=std::clamp(std::abs(J.throttle_in),0.f,1.f);
            if (J.st.shifting) load_t*=std::clamp(J.st.clutch,0.f,1.f);
        } else if (J.driving && &J == jeep_) {
            rpm_t = std::max(std::abs(J.st.rpm), J.tune.engine_idle_rpm);
            load_t = std::clamp(J.throttle_in, 0.0f, 1.0f);
        } else {
            // through its gears
            const size_t ng = std::max<size_t>(J.tune.gears.size(), 1);
            auto rpm_in = [&](int g) {
                const float ratio = J.tune.gears.empty() ? 1.5f : J.tune.gears[size_t(std::clamp(g, 0, int(ng) - 1))];
                return sp / (6.2831853f * std::max(J.wheel_radius, 0.2f)) * 60.0f * ratio * J.tune.final_drive;
            };
            J.snd_gear = std::clamp(J.snd_gear, 0, int(ng) - 1);
            // (as a driver changes: early when he is only keeping his speed, late when he is on it)
            const float up = J.tune.shift_up_rpm(J.snd_load), down = J.tune.shift_down_rpm(J.snd_load);
            if (rpm_in(J.snd_gear) > up && J.snd_gear + 1 < int(ng)) ++J.snd_gear;
            else if (rpm_in(J.snd_gear) < down && J.snd_gear > 0) --J.snd_gear;
            rpm_t = std::max(rpm_in(J.snd_gear), J.tune.engine_idle_rpm);
            const float accel = (sp - sp_prev) / dt;
            load_t = std::clamp(0.24f + accel * 0.30f, 0.0f, 1.0f);
        }
        if (!voiced) rpm_t = std::min(rpm_t, limit);
        if (voiced || has_drive) {
            J.snd_gear=std::max(0,J.st.gear-1);
            J.snd_rpm=rpm_t;
            J.snd_load=load_t;
        }
        else {
            J.snd_rpm += (rpm_t - J.snd_rpm) * std::min(1.0f, dt * 7.0f);
            J.snd_load += (load_t - J.snd_load) * std::min(1.0f, dt * 9.0f);
        }
        const bool own = J.driving && &J == jeep_;
        const float d = own ? glm::distance(pos, eye) : c.d;
        // How loud the engine is beside it: its load and its speed, the kind of car. What is heard
        // of that from where the listener is - distance, tone, Doppler, side, a hill in the way,
        // the echo - is the spatialiser's (audio.h "SOUND IN SPACE"; before 2026-11-25's fifth pass
        // this function had its own loudness and low-pass curves against the distance).
        // The car the player drives is not a source in space: the camera's distance is not the
        // driver's. It is in the middle, through the chase view's 12 kHz or the cabin's low-pass.
        float level = 0.62f * (0.50f + 0.50f * J.snd_load) * (0.60f + 0.40f * std::clamp(J.snd_rpm / limit, 0.0f, 1.0f)) * kGain * J.tune.engine_loudness;
        float ridden_hz = 0.0f;
        // (the driver's near field, the loudest layer: sound_space.h kOwnEngine - the same in the seat and the
        // chase views; from the seat through the cabin's low-pass. Never enclosure-muffled: ridden_hz > 0
        // skips what is between - sound_occlusion.h "ENCLOSURES")
        if (own) { level *= sound_space::kOwnEngine; ridden_hz = 12000.0f; if (cabin) ridden_hz = 2400.0f * (0.55f + 0.45f * J.tune.engine_loudness); }
        if (opponent) level*=field_gain;
        const float health = car_engine_health(J);
        float leak = 0;
        if (cdmg_) if (auto* dc = cdmg_->car(J,false)) leak = dc->exhaust_leak;
        if (!c.wanted || (health < .08f && !voiced)) level = 0.0f;
        // A quiet car plays one loop instead of four (the blend is not heard under the others).
        // By loudness, not by distance, and with a margin: the change is made where it is
        // quietest and not back and forth. It is brought up to date every frame all the same -
        // every fourth frame made its fading a staircase.
        if (own) J.snd_far = false; else if (J.snd_vol < 0.006f) J.snd_far = true; else if (J.snd_vol > 0.010f) J.snd_far = false;
        bool live = own;
        if (!electric && !own && c.wanted && live_left > 0) {
            const WorldSound::Sound* ws = world_sound_->find(it->second);
            if (c.d < (ws && ws->live ? 200.0f : 150.0f)) { live = true; --live_left; }
        }
        CPU_SCOPE("+ca-voice");
        // (2026-12-08: a one-time 160 ms "+ca-voice" in a release smoke test - its parts are named, so the next one says where)
        AudioEngine::Heard heard;
        if (electric) {
            const bool reverse = has_drive ? J.st.gear < 0 : glm::dot(J.snd_vel,glm::vec3(J.st.body[2])) > .3f;
            heard = world_sound_->electric_update(it->second,pos,J.snd_vel,J.snd_rpm,J.snd_load,reverse,level,ridden_hz);
        } else { CPU_SCOPE("+ca-engine"); heard = world_sound_->engine_update(it->second, pos, J.snd_vel, J.snd_rpm, J.snd_load, level, ridden_hz, J.snd_far, live, voiced ? &cars_x_->own_ctl : nullptr, tail, intake, 1-health, leak); }       // (simulated as it sounds: live_engine.h)
        J.snd_vol = heard.gain;       // (the loudness its voice has now: followed by the spatialiser, never jumps)
        // ITS TYRES (2026-11-30): a passing car was engine only - at speed it is mostly tyres. A second
        // source at the car (tyre_synth.h make_roll, a loop): silent under 5 m/s, then with the speed
        // to the power 1.7 (tyre noise grows about 10 dB a doubling), a little higher the faster. The
        // driven car has its own (road_synth.h). Let go with the engine's voice.
        if (!own && g_roll_clip >= 0) {
            CPU_SCOPE("+ca-tyres");
            auto rt = g_roll.find(&J);
            const float want = c.wanted && sp > 5.0f ? 0.40f * std::pow(std::min(sp / 30.0f, 1.5f), 1.7f) * kGain * (opponent ? field_gain:1.f) : 0.0f;
            if (rt == g_roll.end() && want > 0.0f) {
                if (g_roll_clip == 0) {
                    const char* path = "assets/sounds/tyre_roll.wav";
                    std::error_code ec;
                    if (!std::filesystem::exists(path, ec)) tyre::write_roll_wav(path);
                    g_roll_clip = std::filesystem::exists(path, ec) ? 1 : -1;
                    if (g_roll_clip > 0) audio_->load_clip(ClipID::TyreRoll, path);
                }
                if (g_roll_clip > 0) if (const uint32_t h = world_sound_->source_start(ClipID::TyreRoll, sound_space::Shape{ 7.0f, 7000.0f }, true, float(g_roll.size() % 4) * 0.9f)) rt = g_roll.emplace(&J, h).first;
            }
            if (rt != g_roll.end()) {
                const AudioEngine::Heard rh = world_sound_->source_update(rt->second, pos, J.snd_vel, want, std::clamp(0.75f + 0.012f * sp, 0.75f, 1.35f));
                if (static const bool lg = std::getenv("VIBE_LOG_CAR_SOUND") != nullptr; lg && frame_number_ % 90 == 0)
                    log::infof("[car-sound] %s tyres: %.0f m, %.1f m/s, level %.3f, heard %.4f (its engine %.4f)", J.dir.c_str(), double(d), double(sp), double(want), double(rh.gain), double(heard.gain));
            }
        }
        if (static const bool lg = std::getenv("VIBE_LOG_CAR_SOUND") != nullptr; lg && frame_number_ % 90 == 0)
            log::infof("[car-sound] %s%s: %.0f m, %.1f m/s, gear %d, %.0f rpm, load %.2f, level %.3f, heard %.4f%s%s, low-pass %.0f Hz", J.dir.c_str(), own ? " (driven)" : "", double(d), double(sp),
                       J.snd_gear + 1, double(J.snd_rpm), double(J.snd_load), double(level), double(heard.gain), J.snd_far ? " far voice" : "", c.wanted ? "" : " fading out", double(heard.cutoff_hz));
        // VIBE_LOG_SOUND_SPACE=1: what is heard of every car that has a voice, six times a second
        // - a pass-by read as numbers (VIBE_LOG_SOUND_SPACE=<n>, n > 1: every n-th frame; 1: every tenth).
        static const int every = [] { const char* e = std::getenv("VIBE_LOG_SOUND_SPACE"); const int n = e ? std::atoi(e) : 0; return !e ? 0 : n > 1 ? n : 10; }();
        if (every > 0 && frame_number_ % every == 0 && !own)
            log::infof("[sound-space] car %p %s: %6.1f m, gain %.5f (%6.1f dB), low-pass %4.0f Hz, doppler %.4f, pan %+.2f, reverb %.5f, blocked %.2f, %.1f m/s%s", static_cast<void*>(&J),
                       J.dir.substr(J.dir.find_last_of("/\\") + 1).c_str(), double(heard.distance), double(heard.gain), heard.gain > 0.0f ? 20.0 * std::log10(double(heard.gain)) : -999.0,
                       double(heard.cutoff_hz), double(heard.doppler), double(heard.pan), double(heard.send), double(heard.occlusion), double(sp), c.wanted ? "" : " (let go)");
    }
    car_tyre_audio(dt);         // (the driven car's tyres: a burnout, a slide)
    pilot_audio_tick(dt);       // (a piloted aircraft's jet engine: pilot.cpp)
    siren_audio_tick(dt);       // (the sirens: sources of the same spatialiser, after the listener's speed and the surroundings are set)
    // VIBE_LOG_AUDIO_COST=1: every 300 frames, what the mixer cost since the last line (all the
    // engine's sound, on the audio thread) and how many engine voices and loops were in it.
    if (static const bool lg = std::getenv("VIBE_LOG_AUDIO_COST") != nullptr; lg && frame_number_ % 300 == 0) {
        const AudioEngine::MixerCost mc = audio_->mixer_cost_take();
        int voices = 0, loops = 0;
        audio_->engine_counts(voices, loops);
        if (mc.audio_ms > 0.0)
            log::infof("[audio-cost] mixer %.2f ms for %.0f ms of sound = %.3f %% of a core (%.1f us a block, %llu blocks); engine voices %d, loops mixed %d",
                       mc.mix_ms, mc.audio_ms, 100.0 * mc.mix_ms / mc.audio_ms, 1000.0 * mc.mix_ms / double((std::max<uint64_t>)(mc.blocks, 1)), static_cast<unsigned long long>(mc.blocks), voices, loops);
    }
}

// Evening: when a car that drives has its lights on. The clock's lantern factor when the day
// runs (it comes up through the dusk), else the sun's height: on from when the sun is under
// about 12 degrees.
bool VulkanEngine::cars_need_lights() const {
    const float night = env_->night >= 0.0f ? env_->night : 1.0f - glm::smoothstep(4.0f, 16.0f, rt_.sun_pitch_deg);
    return night > 0.10f || rt_.sun_pitch_deg < 12.0f;
}

void VulkanEngine::jeep_fx(std::vector<Vertex>& marks, std::vector<Vertex>& puffs, std::vector<Vertex>& glow, glm::vec3 eye, glm::vec3 R, glm::vec3 U) {
    if (!globe::current().home) return;
    // (a head lamp's glow by day: a third of the night's - a lamp that is on shows, it does not blaze; the dusk brings it up)
    const float head_day = 0.35f + 0.65f * glm::smoothstep(0.001f, 0.2f, std::min(1.0f, 5.0f / daylight_lux(env_->sun_elev > -999.0f ? env_->sun_elev : rt_.sun_pitch_deg, env_->cloud_direct)));
    // A LAMP FAR OFF IS A DIMMER POINT, NOT A CONSTANT BLOB (2026-12-01, the owner: "car lights glow a
    // bit too much, especially the red lights"): the glow was max(r, 0.012 d) - from 20 m on a disc of
    // about five render pixels at full brightness at any distance (1.2 m wide at 100 m). Now never under
    // three render pixels (stable under the upscaler's jitter) and, beyond `far_m` metres, its brightness
    // falls with 1/d^2 (fx.cpp point_glow, the same rule). VIBE_TEST_GLOW_OLD=1: as it was.
    static const bool glow_old = std::getenv("VIBE_TEST_GLOW_OLD") != nullptr;
    const float px_ang = 1.678f / std::max(1.0f, static_cast<float>(render_extent_.height));
    auto flare = [&](glm::vec3 p, glm::vec3 out, float r, glm::vec3 tint, float far_m) {
        const glm::vec3 to = eye - p;
        const float d = glm::length(to);
        const float facing = d > 1e-3f ? glm::dot(to / d, out) : 0.0f;       // (a lamp shines to its own side)
        if (facing < 0.05f || d > 900.0f) return;
        const float k = glm::smoothstep(0.05f, 0.5f, facing);
        const float fall = glow_old || d <= far_m ? 1.0f : (far_m / d) * (far_m / d);
        if (fall < 0.004f) return;
        const float rr = (glow_old ? std::max(r, 0.012f * d) : std::max(r, d * px_ang * 3.0f)) * (0.6f + 0.4f * k);
        const glm::vec3 t = tint * (k * fall), a = R * rr, b = U * rr;
        const Vertex q0{ p - a - b, t, { -1.0f, -1.0f } }, q1{ p + a - b, t, { 1.0f, -1.0f } };
        const Vertex q2{ p + a + b, t, { 1.0f, 1.0f } }, q3{ p - a + b, t, { -1.0f, 1.0f } };
        glow.insert(glow.end(), { q0, q1, q2, q0, q2, q3 });
    };
    // (every car's lamps, the traffic's too: a sprite per lit cluster in its own outline - car_lamps.cpp, 2026-12-03)
    car_lamps_glare(glow, eye, R, U, head_day);
    // (the police cars' light bars: the lamp that is lit, seen from all round)
    if (cars_x_)
        for (const CarTrafficState::Bar& b : cars_x_->bars)
            for (int s = 0; s < 2 && b.agent >= 0; ++s)
                if (b.lit[s]) { const glm::vec3 to = eye - b.lamp[s]; if (glm::dot(to, to) > 1e-4f) flare(b.lamp[s], glm::normalize(to), 0.50f, (s == 0 || b.blue ? glm::vec3(0.10f, 0.28f, 1.0f) : glm::vec3(1.0f, 0.06f, 0.05f)) * 3.4f, 120.0f); }
    for (const JeepState* c : jeep_all_) {
        if (c->posed) {
            const glm::mat4& B = c->st.body;
            const glm::vec3 f = -glm::normalize(glm::vec3(B[2]));
            for (int s = 0; s < 2; ++s) {
            }
        }
        for (int w = 0; w < 4 && !gpu_decals_on(); ++w) {          // (the GPU decal store lays them instead: gpu_decal_tyre)
            const auto& M = c->marks[w];
            for (size_t i = 0; i + 1 < M.size(); ++i) {
                if (M[i].a <= 0.0f) continue;                       // (the end of one mark: a gap to the next)
                const glm::vec3 step = M[i + 1].p - M[i].p;
                const float scale = glm::length(step) * glm::length(M[i].side);
                if (scale < 1.e-6f) continue;
                const glm::vec3 t(std::abs(glm::dot(step, M[i].side)) / scale, 0.f, 0.f);
                const Vertex q0{ M[i].p - M[i].side, t, { M[i].a, -1.0f } }, q1{ M[i].p + M[i].side, t, { M[i].a, 1.0f } };
                const Vertex q2{ M[i + 1].p + M[i + 1].side, t, { M[i + 1].a, 1.0f } }, q3{ M[i + 1].p - M[i + 1].side, t, { M[i + 1].a, -1.0f } };
                marks.insert(marks.end(), { q0, q1, q2, q0, q2, q3 });
            }
        }
        // SMOKE IS NOT DRAWN INTO THE CAR. A puff is a flat round picture turned to the eye, grown
        // to a metre and a half: one at a rear wheel reached right across the car, and from behind
        // everything ahead of it - the seats, the driver - stood in smoke. A puff is drawn no wider
        // than its distance from the body's box allows (jeep_marks keeps its middle outside): small
        // at the tyre, full size once the car has left it behind or it has drifted clear.
        float hx, z0, z1; c->body_box(hx, z0, z1);
        const glm::mat4 Binv = c->puffs.empty() || !c->posed ? glm::mat4(1.0f) : glm::inverse(c->st.body);
        for (const auto& p : c->puffs) {
            const float f = p.age / p.life;
            const float a = 0.34f * std::min(1.0f, p.age * 9.0f) * (1.0f - f) * (1.0f - f);
            float size = p.size;
            if (c->posed && !p.engine) {
                const glm::vec3 l(Binv * glm::vec4(p.p, 1.0f));
                const glm::vec3 o(std::max(std::abs(l.x) - hx, 0.0f), std::max(std::max(-l.y, l.y - 1.6f), 0.0f), std::max(std::max(z0 - l.z, l.z - z1), 0.0f));
                size = std::min(size, glm::length(o) + 0.30f);
            }
            const glm::vec3 t(a, p.bright, p.seed);
            const glm::vec3 r = R * size, u = U * size;
            const Vertex q0{ p.p - r - u, t, { -1.0f, -1.0f } }, q1{ p.p + r - u, t, { 1.0f, -1.0f } };
            const Vertex q2{ p.p + r + u, t, { 1.0f, 1.0f } }, q3{ p.p - r + u, t, { -1.0f, 1.0f } };
            puffs.insert(puffs.end(), { q0, q1, q2, q0, q2, q3 });
        }
    }
}

// ---- Multiplayer: cars (net_state.h "Cars") ---------------------------------------------------
// A car is simulated where its driver sits, and stays that machine's after the driver has got
// out, until somebody else gets in. That machine sends its state (30 times a second while it
// moves, once a second standing - so a player who joins later sees it where it is); every
// other machine draws it from those states and does not simulate it.

// After the simulation (vk_engine.cpp, behind jeep_after_sim): the states of the cars this
// machine simulates, as they are in this frame, stamped with this frame's time. (The session's
// update runs earlier in the frame, before the physics: sent from there, a state was last
// frame's with this frame's time on it - off by one frame's travel, a different amount every
// frame, which other machines saw as a car that jerks.)
void VulkanEngine::jeep_net_send(float dt) {
    // The time these states are of: the frame's, less what the simulation is behind the clock
    // (sim_debt_s_). After a long frame the car has moved less than the clock: stamped with
    // the clock it reached others as a car that slowed down and sped up again. The debt
    // drains at 1 % of the time passing (the car looks 1 % slow meanwhile); too much to make
    // up (the game stood still for a moment) is told as a jump.
    sim_debt_s_ = std::max(0.0f, sim_debt_s_ - 0.01f * dt);
    const bool stood = sim_debt_s_ > 0.4f;
    if (stood) sim_debt_s_ = 0.0f;
    if (!net_) return;
    for (size_t i = 0; i < jeep_all_.size() && i < size_t(net::kMaxCars); ++i) {
        JeepState& J = *jeep_all_[i];
        if (!J.net_mine || !J.posed) continue;
        // A dropped tick is gone permanently. Backdating a driver by the
        // accumulated startup stalls makes fresh packets expire for seconds.
        // Only the fraction waiting for the next physics tick is still owed.
        const bool local=&J==jeep_ && J.spawned;
        const double stamp = frame_clock_s_ - double(local
            ? std::clamp(physics_accumulator_, 0.f, 1.f / 120.f) : sim_debt_s_);
        // VIBE_LOG_CAR_TRUTH=1: every frame, where each car simulated here IS, on the machine's shared clock (ms of
        // std::chrono::steady_clock, the same in two copies on one PC) - the receiver logs where it SHOWS it ("[cartruth]
        // SH"); tools/dev/car_truth.pl lines them up (docs/ARCHITECTURE.md "Remote cars: where they really are").
        // jeep_after_sim blends adjacent poses for drawing. Use the fixed
        // tick's body and wheels together with that tick's velocities.
        static const bool trace=std::getenv("VIBE_LOG_CAR_TRUTH")!=nullptr;
        PhysicsWorld::VehicleState tick;
        bool converging=false;
        if (local && J.driving) {
            for (const auto* other:jeep_all_) {
                if (other==&J || !other->net_driven || other->net_mine || !other->posed || other->net_prediction_s<0) continue;
                const auto p=other->st.body[3]-J.st.body[3];
                const auto v=other->st.velocity-J.st.velocity;
                if (net::approaching_driver(p.x,p.z,v.x,v.z)) { converging=true; break; }
            }
            if (J.net_last_brake!=J.braking() || std::abs(J.net_last_steer-J.st.steer)>.045f)
                J.net_send=0;
        }
        const bool capture=local && (trace || J.net_send<=dt) && physics_->vehicle_state(tick);
        const auto& state=capture ? tick:J.st;
        if (trace && glm::length(state.velocity) > 0.5f) {      // where a car simulated here is, every frame; the receiver: where it is shown (tools/dev/car_truth.pl)
            const double wall = stamp * 1000.0 + (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count() - glfwGetTime() * 1000.0);
            log::infof("[cartruth] TX %.3f %zu %.3f %.3f %.3f %.2f", wall, i, double(state.body[3].x), double(state.body[3].y), double(state.body[3].z), double(glm::length(state.velocity)));
        }
        // (live: it moves - driven or rolling here, or struck and sliding: cars_collide)
        bool live = &J == jeep_ && J.spawned && (J.driving || glm::length(J.st.velocity) > 0.15f);
        if (&J != jeep_ && cars_x_) {
            if (auto it=cars_x_->shove.find(&J); it!=cars_x_->shove.end()) {
                const auto& shove=it->second;
                // The solver can stop or reverse the centre in one tick
                // while the chassis is still rotating about the contact.
                live=shove.claim>0 || glm::length(shove.v)>.03f || std::abs(shove.w)>.03f ||
                     glm::length(J.st.velocity)>.05f || glm::length(J.st.angular_velocity)>.05f;
            }
        }
        J.net_send -= dt;
        // Cover closing traffic and the collision. Distant traffic keeps its cadence.
        const bool impact=live && &J==jeep_ && J.driving && physics_->vehicle_has_pair();
        const float interval=(impact || converging) ? 1.f/60.f : (live ? 1.f/30.f:1.f);
        if (live) J.net_send=std::min(J.net_send,interval);
        if (J.net_send > 0.0f) continue;
        J.net_send=std::max(0.f,J.net_send+interval);
        net::CarState c;
        c.car = uint8_t(i);
        c.key = J.net_key;                                       // (A CAR'S KEY: which car the number is)
        const glm::mat4& B = state.body;
        const glm::quat q = glm::normalize(glm::quat_cast(glm::mat3(B)));
        const glm::mat4 inv = glm::inverse(B);
        for (int k = 0; k < 3; ++k) { c.p[k] = B[3][k]; c.v[k] = state.velocity[k]; c.w[k] = state.angular_velocity[k]; }
        c.q[0] = q.x; c.q[1] = q.y; c.q[2] = q.z; c.q[3] = q.w;
        c.steer = state.steer;
        c.flags = uint8_t((J.driving ? net::kCarDriven : 0) | (J.lights_on ? net::kCarLights : 0) | (J.braking() ? net::kCarBrake : 0));
        c.extra = uint8_t((J.siren ? 1 : 0) | (int(std::lround(glm::clamp(J.tip, 0.0f, 1.0f) * 15.0f)) << 1) | (int(std::lround(glm::clamp(J.load, 0.0f, 1.0f) * 7.0f)) << 5));      // (its own work: car_work_tick)
        for (int w = 0; w < 4; ++w) {
            const float travel = (inv * state.wheel[w][3]).y - J.wheel_pos[w].y;
            c.susp[w] = remote_travel(travel, J.wheel_radius, rolling_radius(state,w,J.wheel_radius));
            c.spin[w] = live ? state.wheel_spin[w] : 0.0f;
            if (state.wheel_contact[w]) c.flags |= uint8_t(net::kCarContact0 << w);
        }
        if (stood) c.flags |= net::kCarTeleport;
        J.net_last_brake=J.braking(); J.net_last_steer=c.steer;
        net_->queue_car(c, stamp);
        // VIBE_TEST_CAR_ECHO=1: what a receiver makes of this state against what is drawn here
        // (the wheels' places and axles, and which way they roll) - once a second.
        if (static const bool echo = std::getenv("VIBE_TEST_CAR_ECHO") != nullptr; echo && live) {
            static float roll_prev[4] = { 0, 0, 0, 0 };
            const net::CarState r = net::unpack_car(net::pack_car(c));
            const auto* damage = cdmg_ ? cdmg_->car(J,false) : nullptr;
            auto echo_state = state;
            echo_state.steer = r.steer;
            float worst_p = 0.0f, worst_ax = 0.0f, rate[4];
            for (int w = 0; w < 4; ++w) {
                echo_state.suspension[w] = r.susp[w];
                auto& m = echo_state.wheel[w];
                m = jeep_wheel_from(J, B, w, r.steer, r.susp[w], 0.0f);
                if (damage) place_remote_hub(echo_state,w,J.wheel_pos[w],J.wheel_radius,
                                             damage->st.wheel_shift(w,J.wheel_pos[w],J.wheel_radius),
                                             (damage->st.flat & (1u<<w))!=0,0,damage->st.history[w],damage->st.hub_bend[w]);
                worst_p = std::max(worst_p, glm::distance(glm::vec3(m[3]), glm::vec3(state.wheel[w][3])));
                worst_ax = std::max(worst_ax, glm::distance(glm::vec3(m[0]), glm::vec3(state.wheel[w][0])));
                // the drawn wheel's roll: its y axis in the frame of the steered, unrolled wheel
                const glm::vec3 y = glm::vec3(glm::inverse(m) * state.wheel[w][1]);
                const float roll = std::atan2(y.z, y.y);
                rate[w] = std::remainder(roll - roll_prev[w], 6.2831853f);
                roll_prev[w] = roll;
            }
            if (frame_number_ % 30 == 0)
                log::infof("[jeep] echo: wheel place off by %.3f m, axle by %.3f; steer %.2f; roll step %.3f (spin x dt %.3f)",
                           double(worst_p), double(worst_ax), double(c.steer), double(rate[2]), double(c.spin[2] / 30.0f));
        }
    }
}

// A car's wheel from what is sent about it: its place under the body, steered, turned.
// (Jolt's wheel frame with the axle along +x: steering is a turn about y, rolling about x.)
glm::mat4 VulkanEngine::jeep_wheel_from(const JeepState& J, const glm::mat4& body, int w, float steer, float susp, float roll) {
    return body * glm::translate(glm::mat4(1.0f), J.wheel_pos[w] + glm::vec3(0.0f, susp, 0.0f)) *
           glm::rotate(glm::mat4(1.0f), w < 2 ? steer : 0.0f, glm::vec3(0.0f, 1.0f, 0.0f)) *
           glm::rotate(glm::mat4(1.0f), roll, glm::vec3(1.0f, 0.0f, 0.0f));
}

// After the session's update: the cars other machines simulate, where their states put them.
void VulkanEngine::jeep_net_receive(float dt) {
    if (!net_) return;
    for (const net::RemoteCar& rc : net_->cars()) {
        if (!rc.fresh) continue;
        // (A CAR'S KEY: the sender's number names the car only when that car here has the state's key - else the car
        //  with that key, wherever it is in this list; none: left alone, never drawn on another car)
        const int ci = net::car_index_for(rc.state.key, int(rc.car), int(jeep_all_.size()), [&](int i) { return jeep_all_[size_t(i)]->net_key; });
        if (ci != int(rc.car)) {
            static std::vector<uint32_t> told;
            const uint32_t id = (uint32_t(rc.car) << 16) | rc.state.key;
            if (std::find(told.begin(), told.end(), id) == told.end() && told.size() < 256) {
                told.push_back(id);
                if (ci < 0) log::warnf("[net] car %d of %08X (key %04X) is no car here: its states are left alone", int(rc.car), rc.sender, unsigned(rc.state.key));
                else log::infof("[net] car %d of %08X (key %04X) is number %d here", int(rc.car), rc.sender, unsigned(rc.state.key), ci);
            }
        }
        if (ci < 0) continue;
        JeepState& J = *jeep_all_[size_t(ci)];
        const net::CarState& s = rc.state;
        const bool driven = (s.flags & net::kCarDriven) != 0 && rc.age < 3.0;
        if (&J == jeep_ && car_entry_busy()) {
            // During the walk to the seat the car is spawned here, but the
            // driver flag is only set at the end of the animation. A parked
            // heartbeat must not remove the chassis underneath the entrant.
            if (!driven) continue;
            car_entry_cancel();
        }
        if (J.net_mine) {
            // Two machines with the same car. Old news (it was theirs before it became ours) is
            // passed over. Otherwise whoever sits in it has it; both sitting in it (they got in
            // in the same moment): the lower id, the same answer on both machines.
            if (rc.age > 3.0) continue;
            if (!driven && cars_x_) { const auto sh = cars_x_->shove.find(&J); if (sh != cars_x_->shove.end() && sh->second.claim > 0.0f) continue; }      // (struck and taken over a moment ago: cars_collide)
            if (J.driving && (!driven || net_->id() < rc.sender)) continue;
            J.net_mine = false;
            if (J.driving && &J == jeep_) jeep_use(true);                  // (out of it)
        }
        if (&J == jeep_ && J.spawned) {                                // (no longer simulated here)
            if (J.patch_busy && J.patch_job.valid()) J.patch_job.wait();
            J.patch_busy = false;
            physics_->vehicle_remove();
            J.spawned = false;
        }
        const bool jump = rc.teleported || J.net_owner != rc.sender || !J.posed;
        J.net_owner = rc.sender;
        J.net_driven = driven;
        J.net_jump = jump || (s.flags & net::kCarTeleport);
        J.net_prediction_s = 0;
        if (s.flags & net::kCarDriven) {
            J.net_prediction_s = rc.buf.contact_current(rc.shown_ms, rc.age)
                ? float(std::clamp((rc.shown_ms - rc.buf.snaps.back().t) * .001, 0., .25)) : -1.f;
        }
        const PhysicsWorld::VehicleState prev = J.st;
        glm::mat4 B = glm::mat4_cast(glm::quat(s.q[3], s.q[0], s.q[1], s.q[2]));
        B[3] = glm::vec4(s.p[0], s.p[1], s.p[2], 1.0f);
        // During the round trip, an extrapolated pre-impact packet drives
        // through the local car. Use only the part of its position error
        // along the locally solved change of speed. Once speeds agree, the
        // incoming state has caught up and is the sole source again.
        bool predicted_contact=false;
        if (driven && !J.net_jump && rc.extrapolated && J.net_prediction_s>=0 && physics_) {
            glm::mat4 contact(1);
            glm::vec2 speed(0);
            if (physics_->vehicle_partner_motion(uint32_t(ci),contact,speed)) {
                const glm::vec2 dv=speed-glm::vec2(s.v[0],s.v[2]);
                predicted_contact=true;
                if (J.net_contact_since<0) J.net_contact_since=rc.shown_ms;
                // The network update runs before this frame's physics ticks.
                // Compare positions at the same instant, then fade out when
                // the samples cover the driver's actual post-impact motion.
                const float ahead=std::clamp(dt+physics_accumulator_,0.f,.030f);
                const glm::vec2 offset=glm::vec2(contact[3].x-B[3].x,contact[3].z-B[3].z)+speed*ahead;
                const auto correction=car_crash::peer_visual_shift(offset,dv,J.net_prediction_s,
                    float(rc.buf.snaps.back().t-J.net_contact_since)*.001f);
                B[3].x+=correction.x;
                B[3].z+=correction.y;
            }
        }
        if (!predicted_contact) J.net_contact_since=-1;
        J.st.body = B;
        J.st.velocity = glm::vec3(s.v[0], s.v[1], s.v[2]);
        J.st.angular_velocity = glm::vec3(s.w[0], s.w[1], s.w[2]);
        J.st.steer = s.steer;
        const auto* damage = cdmg_ ? cdmg_->car(J,false) : nullptr;
        for (int w = 0; w < 4; ++w) {
            J.st.wheel_contact[w] = (s.flags & (net::kCarContact0 << w)) != 0;
            J.st.wheel_spin[w] = s.spin[w];
            // (the wheels' turn is carried on here from their speed: a wheel goes round several
            //  times between two states, so its angle cannot be sent and blended)
            J.net_roll[w] = std::remainder(J.net_roll[w] - s.spin[w] * dt, 6.2831853f);       // (the mesh's frame turns the other way to Jolt's wheel angle)
            J.st.suspension[w] = s.susp[w];
            J.st.rolling_scale[w] = 0;
            if (damage) place_remote_hub(J.st,w,J.wheel_pos[w],J.wheel_radius,
                                         damage->st.wheel_shift(w,J.wheel_pos[w],J.wheel_radius),
                                         (damage->st.flat & (1u<<w))!=0,J.net_roll[w],damage->st.history[w],damage->st.hub_bend[w]);
            else J.st.wheel[w] = jeep_wheel_from(J, B, w, s.steer, s.susp[w], J.net_roll[w]);
        }
        J.lights_on = (s.flags & net::kCarLights) != 0;
        J.siren = (s.extra & 1) != 0; J.tip = float((s.extra >> 1) & 15) / 15.0f; J.load = float(s.extra >> 5) / 7.0f;      // (its own work: car_work_tick)
        J.brake_in = (s.flags & net::kCarBrake) ? 1.0f : 0.0f;
        J.body_prev = jump ? B : prev.body;
        J.posed = true;
        jeep_place(J, jump ? J.st : prev, dt);
        jeep_marks(J, dt);
        if (static const bool tr = std::getenv("VIBE_LOG_CAR_TRUTH") != nullptr; tr && glm::length(J.st.velocity) > 0.5f) {      // (where it is shown: jeep_net_send's TX lines)
            const double wall = frame_clock_s_ * 1000.0 + (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count() - glfwGetTime() * 1000.0);
            if (rc.extrapolated && !rc.buf.snaps.empty() && rc.shown_ms-rc.buf.last_impact_ms<2000.) {
                const auto& raw=rc.buf.snaps.back().s;
                log::infof("[cardrift] %.3f %d %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f",
                    wall,int(rc.car),raw.p[0],raw.p[2],raw.v[0],raw.v[2],s.p[0],s.p[2],rc.buf.drift[0],rc.buf.drift[2],
                    rc.buf.smooth.corr[0],rc.buf.smooth.corr[2],rc.shown_ms-rc.buf.snaps.back().t);
            }
            log::infof("[cartruth] SH %.3f %d %.3f %.3f %.3f %.2f %d %.1f", wall, int(rc.car), double(B[3].x), double(B[3].y), double(B[3].z), double(glm::length(J.st.velocity)), int(rc.extrapolated), rc.buf.snaps.empty() ? 0.0 : rc.buf.snaps.back().t - rc.shown_ms);
        }
        if (static const bool lg = std::getenv("VIBE_LOG_JEEP") != nullptr; lg) {
            // (how evenly it moves here. A frame's step against speed x time: `off`. A steady
            //  difference is a car shown a per cent slow or fast while the delay or the sender's
            //  clock is brought in line - nobody sees that. What is seen as a jerk is that
            //  difference CHANGING from one frame to the next: `worst`.)
            static float worst = 0.0f, off_last = 0.0f;
            static double shown_last = 0.0;
            const float off = glm::length(glm::vec3(B[3]) - glm::vec3(prev.body[3])) - glm::length(J.st.velocity) * dt;
            const float err = std::abs(off - off_last);
            off_last = off;
            if (!jump) worst = std::max(worst, err);
            if (static const char* lv = std::getenv("VIBE_LOG_JEEP_NET"); lv && lv[0] == '2')
                log::infof("[jeep] SH %.3f %.4f %.4f %.4f %.3f %.3f %.3f %.3f", rc.shown_ms, double(s.p[0]), double(s.p[1]), double(s.p[2]), double(s.v[0]), double(s.v[1]), double(s.v[2]), double(dt) * 1000.0);
            if (!jump && err > 0.01f && std::getenv("VIBE_LOG_JEEP_NET"))
                log::infof("[jeep] net step off by %.3f m: frame %.2f ms, shown time moved %.2f ms, extrapolated %d, newest state %.1f ms ahead, %zu states",
                           double(err), double(dt) * 1000.0, rc.shown_ms - shown_last, int(rc.extrapolated), rc.buf.snaps.empty() ? 0.0 : rc.buf.snaps.back().t - rc.shown_ms, rc.buf.snaps.size());
            shown_last = rc.shown_ms;
            if (frame_number_ % 60 == 0) {
                log::infof("[jeep] remote car %d from %08X: pos (%.1f, %.2f, %.1f) %.1f km/h driven %d, a frame's step changed by %.3f m at most",
                           int(rc.car), rc.sender, double(B[3].x), double(B[3].y), double(B[3].z), double(glm::length(J.st.velocity) * 3.6f), int(driven), double(worst));
                worst = 0.0f;
            }
        }
    }
}

// The seat beside the driver: the driver's, mirrored to the other side. The hands lie on the knees.
bool VulkanEngine::jeep_passenger_seat(int car, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::CharacterAnimationInput::SeatExtras* more) const {
    if (car < 0 || size_t(car) >= jeep_all_.size() || !jeep_all_[size_t(car)]->posed) return false;
    const JeepState& J = *jeep_all_[size_t(car)];
    const glm::vec3 seat(-J.hip.x, J.hip.y, J.hip.z);
    hip = J.st.body * glm::translate(glm::mat4(1.0f), seat);
    hand_l = glm::vec3(J.st.body * glm::vec4(seat + glm::vec3(-0.17f, 0.14f, -0.36f), 1.0f));
    hand_r = glm::vec3(J.st.body * glm::vec4(seat + glm::vec3( 0.17f, 0.14f, -0.36f), 1.0f));
    legs = J.legs;
    if (more) jeep_seat_feet(J, true, *more);
    return true;
}

// WHERE A CAR HAS ITS OCCUPANT'S FEET AND BACK (the car's file: JeepState::pedal ..). The
// driver: the right foot's ball on the accelerator's pad, its heel on the floor behind it; the
// left foot on the floor beside the pedals, the toes up the footwell's slope. Beside the
// driver: both feet so, in front of that seat. Nothing where the file does not say.
void VulkanEngine::jeep_seat_feet(const JeepState& J, bool passenger, anim::CharacterAnimationInput::SeatExtras& e) {
    e.back = J.back_deg;
    if (!J.has_feet) return;
    const glm::mat4& B = J.st.body;
    auto w = [&](glm::vec3 p) { return glm::vec3(B * glm::vec4(p, 1.0f)); };
    const float foot = 0.19f;                                   // heel to the ball of the foot
    const glm::vec3 toes(0.0f, foot * 0.42f, -foot * 0.907f);   // (a resting foot: 25 degrees up)
    e.feet = true;
    if (passenger) {
        for (int s = 0; s < 2; ++s) {
            const glm::vec3 heel(-J.hip.x + (s == 0 ? -0.11f : 0.11f), J.floor_y, J.foot_rest.y);
            (s == 0 ? e.heel_l : e.heel_r) = w(heel);
            (s == 0 ? e.ball_l : e.ball_r) = w(heel + toes);
        }
        return;
    }
    const float rise = glm::clamp(J.pedal.y - J.floor_y, 0.02f, foot * 0.9f);
    const glm::vec3 heel_r(J.pedal.x, J.floor_y, J.pedal.z + std::sqrt(foot * foot - rise * rise));
    e.heel_r = w(heel_r);
    e.ball_r = w(glm::vec3(J.pedal.x, J.floor_y + rise, J.pedal.z));
    const glm::vec3 heel_l(J.foot_rest.x, J.floor_y, J.foot_rest.y);
    e.heel_l = w(heel_l);
    e.ball_l = w(heel_l + toes);
}

// The local player riding beside another player's driver: carried with the car, eye at the
// seat's head height. (Called after the simulation, so the walk's own step - gravity - does
// not show: the place is the seat's, every frame.)
void VulkanEngine::jeep_ride_place() {
    if (jeep_ride_ < 0) return;
    if (size_t(jeep_ride_) >= jeep_all_.size() || !jeep_all_[size_t(jeep_ride_)]->posed) { jeep_ride_ = -1; return; }
    const JeepState& J = *jeep_all_[size_t(jeep_ride_)];
    const glm::vec3 eye(ride_hip(jeep_ride_, ride_lean_) * glm::vec4(0.0f, 0.74f, 0.0f, 1.0f));      // (leaned out: the head out of the window - car_entry.cpp)
    (void)J;
    player_.position = eye - (player_.eye_position() - player_.position);
    player_.velocity = J.st.velocity;
    player_.on_ground = true;
    prev_player_position_ = player_.position;
    {   // (the side window being wound down: a parked car is not placed every frame - car_entry.cpp ride_lean_layer)
        static float last_wd = -1.0f;
        JeepState& R = *jeep_all_[size_t(jeep_ride_)];
        const float wd = R.win_down[0] + R.win_down[1];
        if (wd != last_wd) { last_wd = wd; jeep_place(R, R.st, 0.0f); }
    }
    ride_check_bump();
    ride_test_view();
}

// The seat of the car a player drives (another player's: multiplayer.cpp poses them in it).
bool VulkanEngine::jeep_seat_of(uint32_t player, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::CharacterAnimationInput::SeatExtras* more) const {
    for (const JeepState* c : jeep_all_)
        if (c->posed && c->net_owner == player && c->net_driven) { jeep_seat(*c, hip, hand_l, hand_r, legs, more); return true; }
    if (player && boat_seat(player, hip, hand_l, hand_r, legs, more)) return true;      // (... or at a speedboat's wheel)
    return false;
}

// (`more`: for a body that is fitted to the car itself - CharacterAnimationInput::SeatExtras.
//  The hands are then points ON the rim, at a quarter to three, and the wheel's frame, the
//  feet's places and the backrest's lean come with them.)
void VulkanEngine::jeep_seat(const JeepState& J, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::CharacterAnimationInput::SeatExtras* more) {
    const glm::mat4& B = J.st.body;
    hip = B * glm::translate(glm::mat4(1.0f), J.hip);
    // The wheel's own frame: +z along the column toward the driver. The hands hold the rim at
    // ten to two and go round with it - up to a third of a quarter turn, then the wheel slides through them.
    const glm::mat4 W = B * glm::translate(glm::mat4(1.0f), J.steering_hub) *
                        glm::rotate(glm::mat4(1.0f), glm::radians(-J.steering_tilt), glm::vec3(1.0f, 0.0f, 0.0f));
    const float phi = glm::clamp(J.steer_wheel * 9.0f, -1.5f, 1.5f);
    // (2026-11-27, "when turning the arms are blocking the entire camera view": the hands went
    //  round with the rim the whole 86 degrees - at full lock one hand was at the top of the
    //  wheel, its arm across the eye's line. They now go with it 34 degrees, then the rim slides
    //  through them: the high hand stays well under the wheel's top.)
    const float hphi = glm::clamp(phi, -0.60f, 0.60f);
    auto at = [&](float deg) {
        const float th = glm::radians(deg) + hphi;
        return glm::vec3(W * glm::vec4(J.rim_r * std::cos(th), J.rim_r * std::sin(th), 0.07f, 1.0f));
    };
    hand_l = at(160.0f);
    hand_r = at(20.0f);
    legs = J.legs;
    if (more) {
        auto rim = [&](float deg) {
            const float th = glm::radians(deg) + hphi;
            return glm::vec3(W * glm::vec4(J.rim_r * std::cos(th), J.rim_r * std::sin(th), 0.0f, 1.0f));
        };
        hand_l = rim(172.0f);
        hand_r = rim(8.0f);
        more->wheel = true;
        more->hub = glm::vec3(W[3]);
        more->axis = glm::vec3(W[2]);
        more->steer = -phi / 1.5f;
        jeep_seat_feet(J, false, *more);
    }
}

bool VulkanEngine::jeep_driver(glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::CharacterAnimationInput::SeatExtras* more) const {
    if (!has_driven_pose(jeep_)) return false;
    jeep_seat(*jeep_, hip, hand_l, hand_r, legs, more);
    return true;
}


// The cars the grass lies down under (scene UBO car_press, grass_raymarch.frag): the one driven
// here and the nearest other that moves or was just left. Behind a car the grass is still down
// over the stretch it drove in the last second and a half (25 m at most): a straight stretch
// behind where it faces now - in a bend the far end of it lies a little beside the real track.
void VulkanEngine::jeep_grass_press(glm::vec4 out[4]) const {
    for (int i = 0; i < 4; ++i) out[i] = glm::vec4(0.0f);
    if (!globe::current().home) return;                        // (cars stand in home's chart)
    const glm::vec3 eye = player_.eye_position();
    const JeepState* pick[2] = { nullptr, nullptr };
    float best[2] = { 1e9f, 1e9f };
    for (const JeepState* c : jeep_all_) {
        if (!c->posed) continue;
        const float d = glm::distance(glm::vec3(c->st.body[3]), eye);
        if (d > 250.0f) continue;
        for (int k = 0; k < 2; ++k)
            if (d < best[k]) {
                if (k == 0) { best[1] = best[0]; pick[1] = pick[0]; }
                best[k] = d; pick[k] = c;
                break;
            }
    }
    for (int k = 0; k < 2; ++k) {
        const JeepState* c = pick[k];
        if (!c) continue;
        const glm::mat4& B = c->st.body;
        glm::vec2 f(-B[2].x, -B[2].z);
        const float fl = glm::length(f);
        if (fl < 1e-3f || B[1].y < 0.3f) continue;             // (on its side or roof: nothing under it)
        f /= fl;
        const float half_w = 0.5f * std::abs(c->wheel_pos[1].x - c->wheel_pos[0].x) + 0.5f * c->wheel_width + 0.12f;
        const float half_l = 0.5f * std::abs(c->wheel_pos[2].z - c->wheel_pos[0].z) + c->wheel_radius + 0.35f;
        const glm::vec3 mid(B * glm::vec4(0.0f, 0.0f, 0.5f * (c->wheel_pos[0].z + c->wheel_pos[2].z), 1.0f));
        const float along = glm::dot(glm::vec2(c->st.velocity.x, c->st.velocity.z), f);      // (reversing: no stretch behind)
        out[2 * k]     = glm::vec4(mid.x, mid.z, f.x, f.y);
        out[2 * k + 1] = glm::vec4(half_w, half_l, glm::clamp(along * 1.5f, 0.0f, 25.0f), 1.0f);
    }
}


// THE VIEW WIDENS WITH SPEED (2026-11-27, "nicer effect when using boost, a little more FOV"):
// degrees added to the view's angle while driving - up to VIBE_CAR_FOV_SPEED (5) with the speed
// from 55 to 200 km/h, VIBE_CAR_FOV_BOOST (6) more while the boost pushes; eased in over a
// third of a second, out over two thirds (jeep_after_sim). Not in the seat view.
float VulkanEngine::jeep_fov_extra() const {
    if (!has_driven_pose(jeep_)) return 0.0f;
    return jeep_->cam_mode == 3 ? 0.4f * jeep_->fov_extra : jeep_->fov_extra;
}

// The seat view: the eye is in the driver's head (its roll about the line of sight; the driver's
// head is not drawn - player_body.cpp).
bool VulkanEngine::jeep_cockpit() const { return jeep_ && jeep_->driving && jeep_->spawned && jeep_->cam_mode == 3; }
float VulkanEngine::jeep_view_roll() const { return jeep_cockpit() ? jeep_->view_roll : 0.0f; }

// SNOW ON THE CARS (2026-11-27). Winter lays snow on what faces up (scene_ubo.glsl snow_cover),
// cars included; a car that drives loses it: the share it still carries goes down by speed x
// time - 60 s at 72 km/h, never faster than 15 s - and comes back on one that stands in falling
// snow over about three minutes (by how hard it snows). The NPC cars' in npc_cars_place.
// (2026-12-01: and its own wetness - the weather each car carries, engine/weather_surface.h
//  car_weather_step: a roof over it - a ray straight up through what does not move, every half
//  second - keeps rain and snow off; it dries there, and wets when it is driven out into the rain.
//  `snow` is now absolute; jeep_snow_fill hands the shader its share of the ground's.)
template <class Car> static void car_weather_tick(Car& c, float speed, float dt, const PhysicsWorld* phys, CarWeatherIn in, float game_rate) {
    c.roof_check -= dt;
    if (c.roof_check <= 0.0f && phys) {
        c.roof_check = 0.5f;
        const glm::vec3 top = glm::vec3(c.st.body[3]) + glm::vec3(0.0f, 1.6f, 0.0f);
        c.roofed = phys->raycast_static(top, glm::vec3(0.0f, 1.0f, 0.0f), 40.0f).hit;
    }
    in.roofed = c.roofed; in.speed = speed;
    car_weather_step(c.wet, c.snow, in, dt * game_rate, dt);
}
#define VIBE_CAR_WEATHER_IN(in) CarWeatherIn in; \
    in.rain = env_->rain; in.snowfall = env_->snowfall; in.sun = env_->ws_sun; in.wind = wx_cur_.wind; \
    in.humidity = std::max(wx_cur_.fog, 0.6f * wx_cur_.overcast); in.temp_c = env_->temp_c; in.melt_per_h = env_->ws.melt;
void VulkanEngine::cars_snow_tick(float dt) {
    if (dt <= 0.0f) return;
    VIBE_CAR_WEATHER_IN(in)
    for (JeepState* c : jeep_all_) {
        if (!c->posed) continue;
        car_weather_tick(*c, glm::length(c->st.velocity), dt, physics_.get(), in, env_->ws_rate);
    }
}

// The cars' snow for the scene block (scene_ubo.glsl car_snow): the eight posed cars nearest the
// eye within 300 m, two vec4 each - [0] xy the middle (world xz), zw the way it faces; [1] x half
// its width, y half its length, z its floor's height (world y), w the share of its snow left.
// An unused slot has x = 0 (the shader stops there). A car not in the list keeps all its snow.
void VulkanEngine::jeep_snow_fill(glm::vec4 out[16]) const {
    for (int i = 0; i < 16; ++i) out[i] = glm::vec4(0.0f);
    if (!globe::current().home) return;
    const glm::vec3 eye = player_.eye_position();
    std::vector<std::pair<float, const JeepState*>> near_;
    auto add = [&](const JeepState* c) {
        if (!c || !c->posed) return;          // (every car near: each carries its own wetness too)
        const float d = glm::distance(glm::vec3(c->st.body[3]), eye);
        if (d < 300.0f) near_.push_back({ d, c });
    };
    for (const JeepState* c : jeep_all_) add(c);
    for (const NpcCar& nc : npc_cars_) if (nc.agent >= 0) add(nc.car);
    std::sort(near_.begin(), near_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t k = 0; k < near_.size() && k < 8; ++k) {
        const JeepState* c = near_[k].second;
        const glm::mat4& B = c->st.body;
        glm::vec2 f(-B[2].x, -B[2].z);
        const float fl = glm::length(f);
        f = fl > 1e-3f ? f / fl : glm::vec2(0.0f, -1.0f);
        float hx, z0, z1; c->body_box(hx, z0, z1);
        const glm::vec3 mid(B * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f));
        out[2 * k]     = glm::vec4(mid.x, mid.z, f.x, f.y);
        out[2 * k + 1] = glm::vec4(hx + 0.05f, 0.5f * (z1 - z0) + 0.05f, mid.y,
                                   // (w: its snow as a share of the ground's, 0 .. 0.999, plus its own wetness x 255 in the whole part - scene_ubo.glsl car_snow_at, car_wet_at)
                                   std::min(c->snow / std::max(env_->snow, 1e-3f), 0.999f) + std::floor(glm::clamp(c->wet, 0.0f, 1.0f) * 255.0f));
    }
}

// The driven car's tyre and road streams. Each axle has its own resonances.
void VulkanEngine::car_tyre_audio(float dt) {
    for (auto rt = g_roll.begin(); rt != g_roll.end();)       // (a car whose voice is gone by another way: its tyres too)
        if (!car_voices_.count(static_cast<JeepState*>(const_cast<void*>(rt->first)))) { world_sound_->source_stop(rt->second); rt = g_roll.erase(rt); } else ++rt;
    if (!cars_x_ || !audio_ || !audio_->ok() || dt <= 0.0f) return;
    CarTrafficState& X = *cars_x_;
    static const bool off = std::getenv("VIBE_NO_TYRE_SQUEAL") != nullptr; // VIBE_NO_TYRE_SQUEAL=1: disable tyre scrub and squeal on both axles.
    const bool on = !off && jeep_ && jeep_->driving && jeep_->spawned && globe::current().home;
    // car_damage_tick already reports real blows, peer contacts, landings
    // and missing hits recovered from the speed into a supporting face.
    // A second estimate from total speed loss turned scrapes into crashes.
    if (cdmg_) cdmg_->sound(*world_sound_, *audio_, dt);
    // THE ROAD AND THE WIND (2026-11-30, engine/road_synth.h): the driven car's tyres rolling - by the
    // speed of the wheels that stand on something, rougher off the road (grass, sand, snow, rock) -
    // and the air past it by its speed. A stream that rides with the listener as the engine does:
    // through the cabin's low-pass in the seat (where the wind is most of it), open from outside.
    // Started when the car first moves, silent when it stands. VIBE_NO_ROAD_SOUND=1: none;
    // VIBE_LOG_CAR_SOUND=1: what it is given and what comes out, every 1.5 s.
    {
        static const bool no_road = std::getenv("VIBE_NO_ROAD_SOUND") != nullptr;
        const bool ride = jeep_ && jeep_->driving && jeep_->spawned && globe::current().home && !no_road;
        float roll = 0.0f, wind = 0.0f;
        float ground[RoadSynth::kGrounds] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
        if (ride) {
            const JeepState& J = *jeep_;
            const float sp = glm::length(J.st.velocity);
            int down = 0;
            float g[RoadSynth::kGrounds] = {};
            // (car_surface's kinds: 0 road, 1 grass, 2 sand, 3 snow, 4 rock - a dirt road and the quarry's haul road are rock)
            for (int w = 0; w < 4; ++w) if (J.st.wheel_contact[w]) { ++down; g[std::clamp(J.surf_kind[w], 0, int(RoadSynth::kGrounds) - 1)] += 1.0f; }
            if (down) for (int q = 0; q < RoadSynth::kGrounds; ++q) ground[q] = g[q] / float(down);
            roll = std::min(1.0f, sp / 45.0f) * float(down) * 0.25f;
            wind = std::min(1.0f, sp / 60.0f);
            // BUMPS (2026-12-12): a wheel whose spring is compressed faster than 0.5 m/s (a kerb, a joint, a pothole)
            // is a thump in the road stream, by how fast - each wheel at most every 0.08 s
            for (int w = 0; w < 4; ++w) {
                X.own_bump_cool[w] = std::max(0.0f, X.own_bump_cool[w] - dt);
                const float len = J.st.suspension[w];
                if (X.own_susp_has && X.road && sp > 2.0f && J.st.wheel_contact[w]) {
                    const float squeeze = (X.own_susp[w] - len) / std::max(dt, 1.0e-3f);
                    if (squeeze > 0.5f && X.own_bump_cool[w] <= 0.0f) { X.road->bump(std::clamp((squeeze - 0.5f) / 2.5f, 0.05f, 1.0f)); X.own_bump_cool[w] = 0.08f; }
                }
                X.own_susp[w] = len;
            }
            X.own_susp_has = true;
        } else X.own_susp_has = false;
        if (!X.road_snd && roll > 0.02f) {
            if (!X.road) X.road = std::make_unique<RoadSynth>();
            X.road_snd = world_sound_->stream_start("road", [](void* u, float* out, size_t n) { return static_cast<RoadSynth*>(u)->read(out, n); }, X.road.get(), RoadSynth::kRate, sound_space::Shape{ 6.0f, 9000.0f });
        }
        if (X.road_snd) {
            const bool cabin = ride && jeep_->cam_mode == 3;
            X.road->roll.store(roll); X.road->wind.store(wind);
            for (int q = 0; q < RoadSynth::kGrounds; ++q) X.road->surf[q].store(ground[q]);
            X.road->wet.store(env_ ? std::clamp(env_->wet, 0.0f, 1.0f) : 0.0f);
            X.road->cabin.store(cabin ? 1.0f : 0.0f);      // (2026-12-12: the cabin's sound is the synth's own - road_synth.h CABIN - no longer a 1.5 kHz low-pass here)
            const glm::vec3 pos = ride ? glm::vec3(jeep_->st.body[3]) : player_.eye_position();
            const float level = ride ? (cabin ? sound_space::kOwnRoadSeat : sound_space::kOwnRoadChase) : 0.0f;       // (set by the meter with the engine: sound_space.h "the driver's own car")
            const AudioEngine::Heard h = world_sound_->stream_update(X.road_snd, pos, ride ? jeep_->st.velocity : glm::vec3(0.0f), level, cabin ? 6000.0f : 9000.0f);
            if (!ride && h.gain < sound_space::kFloor) { world_sound_->stream_stop(X.road_snd); X.road_snd = 0; }
            if (static const bool lg = std::getenv("VIBE_LOG_CAR_SOUND") != nullptr; lg && (X.road_log -= dt) <= 0.0f) {
                X.road_log = 1.5f;
                log::infof("[car-sound] road: roll %.2f, ground road %.2f grass %.2f sand %.2f snow %.2f dirt %.2f, wet %.2f, wind %.2f, cabin %d, level %.2f, out rms %.4f (heard %.4f)", double(roll),
                           double(ground[0]), double(ground[1]), double(ground[2]), double(ground[3]), double(ground[4]), double(X.road->wet.load()), double(wind), int(cabin), double(level), double(X.road->rms.load()), double(h.gain));
            }
        }
    }
    for (int i=0;i<2;++i) {
        auto& axle=X.tread[i];
        const auto input=on ? axle.contact:tyre::Scrub{};
        axle.contact={};
        if (input.rub>.005f || input.squeal>.005f) axle.tail=.42f;
        else axle.tail=std::max(0.f,axle.tail-dt);
        if (axle.tail<=0 || !jeep_) {
            if (axle.stream) { world_sound_->stream_stop(axle.stream); axle.stream=0; }
            continue;
        }
        axle.voice.set(input,env_ ? env_->wet:0.f);
        if (!axle.stream) {
            axle.stream=world_sound_->stream_start(i ? "rear tyres":"front tyres",
                [](void* p,float* out,size_t n){return static_cast<tyre::Voice*>(p)->read(out,n);},
                &axle.voice,tyre::Voice::rate,sound_space::Shape{6.f,9000.f});
            if (!axle.stream) continue;
        }
        const auto& J=*jeep_;
        const auto centre=.5f*(J.wheel_pos[2*i]+J.wheel_pos[2*i+1]);
        const glm::vec3 pos(J.st.body*glm::vec4(centre,1));
        const bool cabin=J.cam_mode==3;
        world_sound_->stream_update(axle.stream,pos,J.st.velocity,cabin ? .78f:1.f,cabin ? 2800.f:9000.f);
    }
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
namespace {
const std::vector<PhysicsWorld::StaticBox>& aircraft_boxes() {
    static const std::vector<PhysicsWorld::StaticBox> B = [] {
        std::vector<PhysicsWorld::StaticBox> b(2);
        b[0].center = glm::vec3(0.0f, 0.1f, 0.0f);   b[0].half_extents = glm::vec3(0.85f, 1.0f, 4.7f);     // the fuselage
        b[1].center = glm::vec3(0.0f, -0.1f, -0.6f); b[1].half_extents = glm::vec3(4.7f, 0.35f, 1.3f);     // the wing
        return b;
    }();
    return B;
}
glm::mat4 aircraft_body(glm::vec3 pos, glm::vec3 fwd) {
    glm::vec3 f(fwd.x, 0.0f, fwd.z);
    f = glm::dot(f, f) > 1e-6f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, -1.0f);
    glm::mat4 M(1.0f);
    M[0] = glm::vec4(f.z, 0.0f, -f.x, 0.0f); M[2] = glm::vec4(f, 0.0f); M[3] = glm::vec4(pos, 1.0f);
    return M;
}
}  // namespace

void VulkanEngine::jeep_player_colliders(std::vector<collision::AABB>& out) const {
    constexpr float kReach = 24.0f;
    if (spacejet_) for (const SpacejetFlight& f : spacejet_->flights) {
        if (f.taxi < 0) continue;
        if (std::abs(f.pos.x - player_.position.x) > kReach || std::abs(f.pos.z - player_.position.z) > kReach) continue;
        const glm::mat4 M = aircraft_body(f.pos, f.fwd);
        for (const auto& b : aircraft_boxes()) {
            const glm::vec3 h = b.half_extents;
            const bool along_z = h.z >= h.x;
            const float len = along_z ? h.z : h.x, wid = along_z ? h.x : h.z;
            const int n = glm::clamp(int(std::ceil(len / std::max(wid, 0.2f))), 1, 8);
            const float seg = len / float(n);
            for (int k = 0; k < n; ++k) {
                const float off = -len + seg * (2.0f * float(k) + 1.0f);
                glm::vec3 lc = b.center, lh = h;
                if (along_z) { lc.z += off; lh.z = seg; } else { lc.x += off; lh.x = seg; }
                glm::vec3 mn, mx;
                world_aabb_of_box(M * glm::translate(glm::mat4(1.0f), lc), lh, mn, mx);
                out.push_back({ mn, mx });
            }
        }
    }
    // (the cars of the NPC engine too: the ones shown)
    std::vector<const JeepState*> cars;
    for (size_t i = 0; i < jeep_all_.size(); ++i) {
        const JeepState& J = *jeep_all_[i];
        if (!J.loaded || !J.posed) continue;
        if (J.driving || int(i) == jeep_ride_) continue;            // (the one this player is in)
        cars.push_back(&J);
    }
    for (const NpcCar& c : npc_cars_) if (c.agent >= 0) cars.push_back(c.car);
    for (const JeepState* jp : cars) {
        const JeepState& J = *jp;
        const glm::vec3 c(J.st.body[3]);
        if (std::abs(c.x - player_.position.x) > kReach || std::abs(c.z - player_.position.z) > kReach) continue;
        for (const auto& b : J.boxes) {
            const glm::vec3 h = b.half_extents;
            const bool along_z = h.z >= h.x;
            const float len = along_z ? h.z : h.x, wid = along_z ? h.x : h.z;
            const int n = glm::clamp(int(std::ceil(len / std::max(wid, 0.2f))), 1, 8);
            const float seg = len / float(n);
            for (int k = 0; k < n; ++k) {
                const float off = -len + seg * (2.0f * float(k) + 1.0f);
                glm::vec3 lc = b.center, lh = h;
                if (along_z) { lc.z += off; lh.z = seg; } else { lc.x += off; lh.x = seg; }
                glm::vec3 mn, mx;
                world_aabb_of_box(J.st.body * glm::translate(glm::mat4(1.0f), lc), lh, mn, mx);
                out.push_back({ mn, mx });
            }
        }
    }
    // WHO STANDS ON ONE GOES WITH IT (engine/platform_carry.h; 2026-12-04). This pass runs once a tick, just before
    // the walker's own step: the player as the last step left him, each car where it was at the last pass (`prev`)
    // and where it is now. Did he stand on a car's box as it was? Then he is moved as that car moved since
    // (game_loop.cpp takes platform::pending()). VIBE_NO_CARRY=1: as before (the floor slides away).
    // VIBE_LOG_CARRY=1: once a second while carried, the car's speed and where he stands on it.
    {
        static std::vector<std::pair<const JeepState*, glm::mat4>> prev;
        static bool was_on = false;
        static const bool no_carry = std::getenv("VIBE_NO_CARRY") != nullptr, log_carry = std::getenv("VIBE_LOG_CARRY") != nullptr;
        platform::Pending& P = platform::pending();
        P.carry = platform::Carry{}; P.got_on = P.got_off = false;
        const glm::vec3 feet = player_.position + glm::vec3(0.0f, player_.shape().min.y, 0.0f);
        if (!no_carry && player_.on_ground && !fly_mode_) {
            for (const auto& [jp, was] : prev) {
                const JeepState* now = nullptr;
                for (const JeepState* c : cars) if (c == jp) { now = c; break; }
                if (!now) continue;
                bool st = false;
                for (const auto& b : now->boxes) if (platform::stands_on(was, b.center, b.half_extents, feet, 0.40f)) { st = true; break; }
                if (!st) continue;
                P.carry = platform::carry(was, now->st.body, player_.position);
                if (!P.carry.on) continue;
                // (the speed: over the game's fixed step, smoothed - the cars move once a frame, this runs once a tick)
                const glm::vec3 v = P.carry.move / (1.0f / 120.0f);
                P.vel = was_on ? glm::mix(P.vel, v, 0.08f) : glm::vec3(now->st.velocity);
                if (log_carry) {
                    static float lt = 0.0f; lt += 1.0f / 120.0f;
                    if (lt >= 1.0f) { lt = 0.0f; const glm::vec3 l(glm::inverse(now->st.body) * glm::vec4(feet, 1.0f)); log::infof("[carry] on %s at %.1f m/s: the feet at (%.2f, %.2f, %.2f) of the car, the player at (%.1f, %.1f, %.1f)", now->dir.c_str(), double(glm::length(P.vel)), double(l.x), double(l.y), double(l.z), double(player_.position.x), double(player_.position.y), double(player_.position.z)); }
                }
                break;
            }
        }
        P.got_on = P.carry.on && !was_on;
        P.got_off = !P.carry.on && was_on;
        if (!P.carry.on && !P.got_off) P.vel = glm::vec3(0.0f);
        was_on = P.carry.on;
        prev.clear();
        for (const JeepState* jp : cars) {
            const glm::vec3 c(jp->st.body[3]);
            if (std::abs(c.x - player_.position.x) < kReach && std::abs(c.z - player_.position.z) < kReach) prev.emplace_back(jp, jp->st.body);
        }
    }
}

// engine's, within `reach` of `at`. Not the driven one (it is a vehicle of the physics already).
// THE INSIDE OF A CAR, for a body that died in it (2026-12-01, the owner: "when shooting someone driving
// The cars that have no physics of their own, as bodies for what has fallen beside them
// (ragdoll.cpp corpse_obstacles; PhysicsWorld::corpse_cars_set): the parked ones and the NPC
// a car, the body falls through the car"). The car's collision boxes are solid blocks - the cabin box holds
// the seats - so a ragdoll made in a seat started deep inside a box and the physics pushed it out through
// the floor. A body whose pelvis is inside the cabin gets the cabin's inside instead (kCorpseInside bit on
// the key): floor, firewall, dashboard and the wheel's hub, the two front seats (cushion and back) and a
// rear bench if there is room, doors (sill-high on an open car), roof (if the car has one), back wall -
// boxes 15 cm thick in the car's frame, from the car file's own numbers (hip_driver, steering_hub,
// floor_y, pedal_gas, the collision boxes). corpse_obstacles also pins the pelvis to it (a seat belt).
namespace {
constexpr uint32_t kCorpseInside = 0x40000000u;
struct CarInside { std::vector<PhysicsWorld::StaticBox> boxes; glm::vec3 lo{0.0f}, hi{0.0f}; };
const CarInside& car_inside(const std::string& dir, glm::vec3 hip_d, glm::vec3 hub, const std::vector<PhysicsWorld::StaticBox>& boxes,
                            bool has_feet, float floor_d, glm::vec3 pedal) {
    static std::map<std::string, CarInside> made;
    auto it = made.find(dir);
    if (it != made.end()) return it->second;
    CarInside& in = made[dir];
    using SB = PhysicsWorld::StaticBox;
    const glm::vec3 hip(std::abs(hip_d.x), hip_d.y, hip_d.z);
    const float T = 0.15f;
    float W = 0.0f, rear = hip.z + 0.45f;
    bool roofed = false;
    float roof_box = 1e9f;
    for (const SB& b : boxes) {
        W = std::max(W, std::abs(b.center.x) + b.half_extents.x);
        const float z0 = b.center.z - b.half_extents.z, z1 = b.center.z + b.half_extents.z, top = b.center.y + b.half_extents.y;
        if (hip.z >= z0 && hip.z <= z1) {
            if (hip.y >= b.center.y - b.half_extents.y && hip.y <= top) rear = std::max(rear, z1);
            if (top > hip.y + 0.75f) { roofed = true; roof_box = std::min(roof_box, top); }
        }
    }
    rear = std::min(rear, hip.z + 1.7f) - 0.05f;
    const float floor_y = has_feet ? floor_d : hip.y - 0.32f;
    const float win = W - 0.12f;                                                 // (the doors' inner face)
    const float roof = roofed ? std::min(hip.y + 0.95f, roof_box - 0.06f) : hip.y + 0.35f;      // (an open car: the sides sill-high, no roof)
    const float dash = hub.z - 0.10f;                                            // (the dashboard's face)
    const float fire = has_feet ? std::min(pedal.z - 0.12f, dash - 0.25f) : dash - 0.55f;
    auto box = [&](glm::vec3 lo, glm::vec3 hi) { in.boxes.push_back({ (lo + hi) * 0.5f, glm::max((hi - lo) * 0.5f, glm::vec3(0.02f)) }); };
    box({ -W, floor_y - T, fire - T }, { W, floor_y, rear + T });                           // floor
    box({ -W, floor_y, fire - T }, { W, hub.y + 0.10f, fire });                             // firewall
    box({ -W, hub.y - 0.22f, fire }, { W, hub.y + 0.08f, dash });                           // dashboard
    box({ -hip.x - 0.12f, hub.y - 0.12f, dash }, { -hip.x + 0.12f, hub.y + 0.12f, hub.z + 0.03f });   // the wheel's hub (driver's side, -x)
    for (float s : { -1.0f, 1.0f }) {
        box({ s * hip.x - 0.24f, floor_y, hip.z - 0.22f }, { s * hip.x + 0.24f, hip.y - 0.13f, hip.z + 0.27f });     // seat cushion
        box({ s * hip.x - 0.24f, hip.y - 0.13f, hip.z + 0.27f }, { s * hip.x + 0.24f, hip.y + 0.62f, hip.z + 0.37f });  // seat back
        box({ s * win, floor_y, fire - T }, { s * (win + T), roof, rear + T });            // door / side
    }
    if (rear - hip.z > 1.15f) {
        box({ -win, floor_y, hip.z + 0.70f }, { win, hip.y - 0.13f, hip.z + 1.15f });       // rear bench
        box({ -win, hip.y - 0.13f, std::min(hip.z + 1.25f, rear - 0.1f) }, { win, hip.y + 0.55f, std::min(hip.z + 1.35f, rear) });
    }
    box({ -W, floor_y, rear }, { W, roof, rear + T });                                       // back wall
    if (roofed) box({ -W, roof, fire - T }, { W, roof + T, rear + T });                     // roof
    // (whose pelvis lies in here is inside)
    in.lo = glm::vec3(-win, floor_y - 0.10f, dash - 0.20f);
    in.hi = glm::vec3(win, (roofed ? roof : hip.y + 0.80f), rear);
    log::infof("[ragdoll] the inside of %s: %zu boxes, %s, floor %.2f, top %.2f, dash %.2f .. back %.2f", dir.c_str(), in.boxes.size(), roofed ? "roofed" : "open", double(floor_y), double(roof), double(dash), double(rear));
    return in;
}
}  // namespace

float VulkanEngine::corpse_car_bodies(glm::vec3 at, float reach, std::vector<PhysicsWorld::CorpseCar>& out, bool exterior) const {
    float cabin = 0.f;
    auto add = [&](const JeepState& J, uint32_t key) {
        if (!J.loaded || !J.posed || J.boxes.empty()) return;
        const glm::vec3 c(J.st.body[3]);
        if (std::abs(c.x - at.x) > reach || std::abs(c.z - at.z) > reach || std::abs(c.y - at.y) > reach) return;
        // (a body in the cabin: the cabin's inside - car_inside)
        const glm::vec3 l = glm::vec3(glm::inverse(J.st.body) * glm::vec4(at, 1.0f));
        const CarInside& in = car_inside(J.dir, J.hip, J.steering_hub, J.boxes, J.has_feet, J.floor_y, J.pedal);
        if (!exterior && glm::all(glm::greaterThanEqual(l, in.lo)) && glm::all(glm::lessThanEqual(l, in.hi))) {
            out.push_back({ key | kCorpseInside, J.st.body, in.boxes.data(), in.boxes.size() });
            // Use this frame's actual cabin bounds. The pin can outlive a car's pool assignment.
            if (cdmg_) {
                const auto it = cdmg_->cars.find(&J);
                if (it != cdmg_->cars.end() && it->second) {
                    const auto& damage = *it->second;
                    const auto& s = damage.st;
                    cabin = std::max(cabin, crashfx::fire_sources(s.fire, s.fire_age, s.fire_total,
                                                                 s.burn, s.exploded, damage.since_blast).cabin);
                }
            }
            return;
        }
        out.push_back({ key, J.st.body, J.boxes.data(), J.boxes.size() });
    };
    for (size_t i = 0; i < jeep_all_.size(); ++i)
        if (!(jeep_all_[i]->driving && jeep_all_[i] == jeep_)) add(*jeep_all_[i], 1u + uint32_t(i));
    for (size_t i = 0; i < npc_cars_.size(); ++i)
        if (npc_cars_[i].agent >= 0) add(*npc_cars_[i].car, 1000u + uint32_t(i));
    return cabin;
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
namespace {
const glm::vec3 kPolicePaint(0.86f, 0.86f, 0.84f);       // the police's white (2026-12-10: olive drab before - the livery is the model's: assets/police)
constexpr int kPolicePool = 8;                               // police car models lent at once (the traffic's 2, up to 3 added by a hunt, the scenes')
// THE PAINT'S FINISH (npc/car_kinds.h car_finish): the material a painted part is drawn with - cube.frag /
// deferred_lighting.frag "CAR PAINT": -6 a clear coat over solid paint, -13 over metallic flakes, -14 matte
// (satin, no coat), -15 a work vehicle's coat dulled by dust.
int finish_tex(npc::PaintFinish f) { return f == npc::kFinishMetallic ? -13 : f == npc::kFinishMatte ? -14 : f == npc::kFinishWork ? -15 : -6; }
// A car's paint and finish on every drawn part that carries the body's paint.
template <class Draws, class Car>
void paint_car(Draws& draws, const Car& J, const glm::vec3& paint, int tex) {
    for (size_t i = 0; i < J.painted.size(); ++i)
        if (J.painted[i]) { auto& g = draws[J.draw_first + i]; g.tint = paint; g.fallback = paint; g.tex_albedo = g.tex_normal = tex; }
}
// Apply service liveries before selecting a civilian paint.
glm::vec3 npc_paint_of(uint8_t look, bool police, bool ambulance, int& tex) {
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
}

// EVERY ROAD VEHICLE (2026-12-01, the owner: "make sure we can drive every car, also from NPCs"): besides the
// NPC world's own cars, a commuter's car (npc::Commute::take, through npc::World::take_car - its view number
// from npc::kMaxAgents), an ambulance (npc::Medic::take: its case goes back to the dispatcher) and a quarry
// lorry (npc::Quarry::take: with its load) are taken the same three steps. Which of the services a view is
// (`service`): 1 an ambulance (k), 2 a lorry (k), 0 neither. The shuttle bus is not (npc::World::can_take_car).
int VulkanEngine::car_wire_kind(const JeepState& J) const { return dir_kind(J.dir); }      // (the tow yard: what kind a players' car is - npc/car_kinds.h; -1 none)

int VulkanEngine::npc_service_of(int agent, int& k) const {
    k = -1;
    if (agent < npc::kMaxViews || agent == net::kNoTakeView) return 0;      // (kNoTakeView: a car of the tow yard - nobody's view)
    if (medic_ && medic_->sim && agent >= int(medic_->view0) && agent < int(medic_->view0 + 3 * medic_->units.size()) && (agent - int(medic_->view0)) % 3 == 0) { k = (agent - int(medic_->view0)) / 3; return 1; }
    if (quarry_ && quarry_->sim && agent >= int(quarry_->view0) && agent < int(quarry_->view0 + quarry_->units.size())) { k = agent - int(quarry_->view0); return 2; }
    // (2026-12-05, the owner: "make possible that we can drive all cars": the road works' tipper and pickup, the
    //  recovery trucks, the rollers - 3, k as npc::Works::can_take counts them)
    if (works_ && works_->sim && agent >= int(works_->view0)) {
        const int rel = agent - int(works_->view0), per = 6, teams = int(works_->units.size());
        if (rel < per * teams && rel % per < 2) { k = 2 * (rel / per) + rel % per; return 3; }
        if (rel < per * teams && rel % per == 2) { k = 2 * npc::Works::kTeams + npc::Works::kTows + rel / per; return 3; }      // (the roller: its driver's view names it)
        const int tr = agent - int(works_->tow_view0);
        if (works_->tow_view0 > 0 && tr >= 0 && tr < 2 * int(works_->tows.size()) && tr % 2 == 0) { k = 2 * npc::Works::kTeams + tr / 2; return 3; }
    }
    return 0;
}

car_access::Target VulkanEngine::fleet_access(int slot) const {
    using namespace car_access;
    if (slot < 0 || size_t(slot) >= jeep_all_.size()) return {};
    const JeepState* c = jeep_all_[size_t(slot)];
    if (!c || !c->posed) return {};
    Mode mode = c->access;
    if (c->net_owner && c->net_driven) {
        // The sender of an empty car only keeps its pose in sync. It uses
        // the same door rules as a local parked car. AI drivers have no seat.
        mode = Mode::Locked;
        if (net_) for (const auto& peer : net_->players()) {
            if (peer.id != c->net_owner || !peer.fresh) continue;
            mode = Mode::Passenger;
            break;
        }
    }
    if (mode != Mode::Passenger && glm::length(c->st.velocity) > npc::kTakeSpeed) mode = Mode::Moving;
    return {mode,slot,-1,c->net_key,car_reach(*c,player_.eye_position())};
}

car_access::Target VulkanEngine::npc_access(int agent, const JeepState* shown) const {
    using namespace car_access;
    if (!npc_ || agent < 0 || size_t(agent) >= npc_views_.size()) return {};
    const npc::View& v = npc_views_[size_t(agent)];
    int k = -1;
    const int service = npc_service_of(agent,k);
    const bool roller = service == 3 && k >= 2*npc::Works::kTeams + npc::Works::kTows;
    const bool bus = (v.style & npc::kCarBus) != 0;
    if (!roller && (v.kind != npc::Kind::Car || v.hidden)) return {};
    Target result{Mode::Unavailable,-1,agent,v.look};
    if (npc_cars_.empty() || jeep_all_.size() < 4 || jeep_all_.size() >= size_t(net::kMaxCars)) return result;

    // Buses and rollers have their own models, outside the pool lent to traffic.
    auto reach = [&](glm::vec3 pos, float yaw, float height, float half) {
        const glm::vec3 f(std::sin(yaw),0.f,-std::cos(yaw));
        const glm::vec3 d = player_.eye_position() - (pos + glm::vec3(0,height,0));
        return glm::length(d - f * glm::clamp(glm::dot(d,f),-half,half));
    };
    if (roller) {
        const int team = k - 2*npc::Works::kTeams - npc::Works::kTows;
        if (!g_roller_model || size_t(team) >= works_->units.size()) return result;
        const auto& c = works_->units[size_t(team)].car[npc::Works::Roller];
        if (c.gone || !c.parked || std::abs(c.speed) > npc::kTakeSpeed) return result;
        result.distance = reach(c.pos,c.yaw,1.5f,1.6f);
    } else {
        if (v.style & npc::kCarCarried) return result;
        if (std::abs(v.speed) > npc::kTakeSpeed) { result.mode = Mode::Moving; return result; }
        if (bus) {
            if (!bus_model_) return result;
            result.distance = reach(v.pos,v.yaw,1.f,3.8f);
        } else {
            if (!shown) for (const auto& c : npc_cars_)
                if (c.agent == agent && c.car->posed) { shown = c.car; break; }
            if (shown) result.distance = car_reach(*shown,player_.eye_position());
        }
    }
    const bool available = service == 1 ? medic_->sim->replica() || medic_->sim->can_take(k)
                         : service == 2 ? quarry_->sim->replica() || quarry_->sim->can_take(k)
                         : service == 3 ? works_->sim->replica() || works_->sim->can_take(k)
                         : agent < npc::kMaxViews && (npc_->replica() || npc_->can_take_car(agent));
    if (available) result.mode = service || bus || (v.style & npc::kCarPolice)
                                ? Mode::Open : civilian(uint32_t(agent),v.look);
    return result;
}

// A CAR IN A PLACE'S BAY (2026-12-25, the owner: "in some places i cannot find a car to drive in. they are all locked"). The cars on a
// package's `bay` lines were scenery: hundreds of cars nobody could open. Getting in makes one a players' car (npc_car_make, as a car of
// the tow yard: nobody's view) and takes the copy out of its bay, on every machine by its place. `at`: where one is looked for.
car_access::Target VulkanEngine::parked_access(glm::vec3 at) const {
    using namespace car_access;
    ParkedCar c;
    if (!npc_ || npc_cars_.empty() || jeep_all_.size() < 4 || !pkg_parked(at, 6.0f, c)) return {};
    Target t{ jeep_all_.size() >= size_t(net::kMaxCars) ? Mode::Unavailable : Mode::Open, -1, -1, c.id };
    t.parked = int(c.id);
    const glm::vec3 f(std::sin(c.yaw), 0.f, -std::cos(c.yaw)), d = player_.eye_position() - (c.pos + glm::vec3(0.f, 1.f, 0.f));
    t.distance = glm::length(d - f * glm::clamp(glm::dot(d, f), -.75f, .75f));
    return t;
}

// The record of it; `made`: this machine numbered it (alone, or the host), so the caller may step in.
bool VulkanEngine::take_parked(glm::vec3 at, uint32_t taker) {
    ParkedCar c;
    if (!pkg_parked(at, 2.5f, c)) return false;
    net::NpcCarTaken t;
    t.agent = uint16_t(net::kNoTakeView); t.taker = taker;
    const uint8_t slot = uint8_t(uint32_t(std::abs(c.pos.x * 7.f + c.pos.z * 13.f)) % 21u);
    const uint8_t look = uint8_t(slot * npc::kCarKinds + (c.kind == npc::kMuscle ? int(npc::kSaloon) : c.kind));
    t.kind = uint8_t(npc::car_wire_kind(c.kind)); t.look = c.kind == npc::kMuscle ? npc::car_look_muscle(look) : npc::car_model_look(c.kind, look);
    t.p[0] = c.pos.x; t.p[1] = c.pos.y; t.p[2] = c.pos.z; t.yaw = -c.yaw;
    if (net_ && net_->role() == net::Role::Client) {              // (the host numbers it; its answer puts us in: npc_hits.cpp)
        if (npc_take_asked_ > 0.f) return false;
        net::Event e = net::pack_taken(t);
        e.kind = net::Event::NpcCarTake; e.b[1] = float(t.kind); e.b[2] = float(t.look); e.from = net_->id(); e.to = uint32_t(net::kNoTakeView);
        net_->send_event(e);
        npc_take_asked_ = .6f;
        return false;
    }
    return parked_make(t);
}

bool VulkanEngine::parked_make(net::NpcCarTaken t) {
    if (jeep_all_.size() >= size_t(net::kMaxCars)) return false;
    t.car = uint8_t(jeep_all_.size());
    if (!npc_car_make(t)) return false;
    wanted_crime(t.taker, int(game::wanted::Crime::AutoTheft), { t.p[0], t.p[1], t.p[2] });
    if (net_) net_->send_event(net::pack_taken(t));
    return true;
}

car_access::Target VulkanEngine::nearby_car() const {
    using namespace car_access;
    Target closest;
    auto consider = [&](Target t) {
        if (t.within() && t.distance < closest.distance && t.mode != Mode::Unavailable && t.mode != Mode::Moving) closest = t;
    };
    for (size_t i = 0; i < jeep_all_.size(); ++i) consider(fleet_access(int(i)));
    if (!npc_ || npc_cars_.empty()) return closest;
    for (const auto& c : npc_cars_)
        if (c.agent >= 0 && c.car->posed) consider(npc_access(c.agent,c.car));
    consider(parked_access(player_.eye_position()));
    if (bus_model_) for (size_t i = 0; i < npc_views_.size() && i < size_t(npc::kMaxAgents); ++i) {
        const auto& v = npc_views_[i];
        if (v.kind == npc::Kind::Car && (v.style & npc::kCarBus)) consider(npc_access(int(i)));
    }
    if (g_roller_model && works_ && works_->sim)
        for (size_t t = 0; t < works_->units.size(); ++t) consider(npc_access(int(works_->view0) + 6*int(t) + 2));
    return closest;
}

bool VulkanEngine::enter_target(const car_access::Target& target, bool hacked) {
    using namespace car_access;
    if (!target.within() || target.mode == Mode::None) return false;
    if (target.mode == Mode::Passenger) {
        jeep_ride_ = target.fleet;
        fly_mode_ = false;
        return true;
    }
    if (target.mode != Mode::Open && !(target.mode == Mode::Hackable && hacked)) {
        hud_notice(target.mode == Mode::Hackable ? "LOCKED    /    Press ` for AR" : "VEHICLE LOCKED",1.8f);
        return true;
    }
    int selected = target.fleet;
    if (target.parked >= 0) {
        ParkedCar c;
        if (!pkg_parked_id(uint32_t(target.parked), c)) return false;
        selected = int(jeep_all_.size());
        if (!take_parked(c.pos, net_ ? net_->id() : 0u)) return true;
    }
    if (target.agent >= 0) {
        selected = int(jeep_all_.size());
        if (!npc_request_car(target.agent,hacked)) return true;   // remote entry waits for the assigned car number
    }
    if (selected < 0 || size_t(selected) >= jeep_all_.size()) return false;
    if (hacked) jeep_all_[size_t(selected)]->access = Mode::Open;
    return jeep_enter(selected);
}

// Process the same Use binding as boarding. Only a fresh, visible target from
// the last drawn frame can start a hold. Never fall through to a neighbour.
bool VulkanEngine::ar_vehicle_input(bool pressed, bool held, float dt) {
    using namespace car_access;
    if (!held && !ar_hold_.active()) return false;
    if (!held || state_ != State::Playing || terrain_edit_mode_ || hud_mode() != HudMode::OnFoot ||
        !jeep_ || jeep_driving() || jeep_ride_ >= 0 || car_entry_busy() ||
        ar_vehicle_.mode == Mode::None || frame_number_ > ar_vehicle_frame_ + 1) {
        ar_hold_ = {};
        return false;
    }
    const Target& focus = ar_vehicle_;
    const Target live = focus.fleet >= 0 ? fleet_access(focus.fleet)
                      : focus.agent >= 0 ? npc_access(focus.agent)
                      : focus.parked >= 0 ? parked_access(player_.eye_position()) : focus;
    if (!focus.same(live) || !live.within() || !focus.within()) {
        ar_hold_ = {};
        return false;
    }
    const auto action = ar_hold_.step(live,pressed,held,dt);
    if (action == car_access::Action::Begin && live.agent >= 0 && net_ && net_->role() == net::Role::Client) {
        net::Event e{};
        e.kind = net::Event::NpcCarTake; e.from = net_->id(); e.to = uint32_t(live.agent);
        e.a[0] = 1.f; e.a[1] = float(live.identity);
        net_->send_event(e);
    }
    if (action == car_access::Action::Complete) {
        log::infof("[ar] unlocked fleet %d NPC %d",live.fleet,live.agent);
        enter_target(live,true);
    } else if (pressed && live.mode != Mode::Hackable) enter_target(live);
    return true;
}

bool VulkanEngine::npc_request_car(int agent, bool hacked) {
    const bool replica = npc_->replica();
    int sk = -1;
    const int sv = npc_service_of(agent, sk);
    // (a client never numbers a car itself, even while its copy of the world is not the host's yet - the moment after
    //  joining: the number would be the host's for another car. A CAR'S KEY)
    const bool authority = (sv == 1 ? !medic_->sim->replica() : sv == 2 ? !quarry_->sim->replica() : sv == 3 ? !works_->sim->replica() : !replica) &&
                           !(net_ && net_->role() == net::Role::Client);
    if (authority) return npc_host_take(agent, net_ ? net_->id() : 0u, hacked);
    if (!net_ || npc_take_asked_ > 0.0f) return false;
    net::Event e{};
    e.kind = net::Event::NpcCarTake; e.from = net_->id(); e.to = uint32_t(agent);
    e.a[0] = hacked ? 2.f : 0.f; e.a[1] = float(npc_views_[size_t(agent)].look);
    net_->send_event(e);
    npc_take_asked_ = 0.6f;
    log::infof("[jeep] asked the host for NPC car %d", agent);
    return false;                                              // (not ours yet: the host's answer puts us in it)
}

// What a taken car's record says of it - its kind on the wire, look, paint, where its body stands - from its view and
// the model it is shown with (npc_host_take; the tow yard keeps a towed NPC car by the same record: places/tow_yard.cpp).
// t.car and t.taker are the caller's.
void VulkanEngine::npc_taken_record(int agent, net::NpcCarTaken& t) const {
    t = net::NpcCarTaken{};
    if (agent < 0 || size_t(agent) >= npc_views_.size()) return;
    const npc::View v = npc_views_[size_t(agent)];
    t.agent = uint16_t(agent); t.look = v.look; t.kind = uint8_t(npc::car_kind(v.look));
    t.p[0] = v.pos.x; t.p[1] = v.pos.y; t.p[2] = v.pos.z; t.yaw = -v.yaw;
    if (v.style & npc::kCarBus) t.kind = uint8_t(npc::kBus);      // (the shuttle: its own car model, bus_model_)
    if ((v.style & npc::kCarPolice) && v.kind == npc::Kind::Car) t.paint |= net::kTakenPolice;      // (its paint is decided here, once: npc_car_make)
    // (the model it is shown with here says what kind it is: the look only asks for one)
    for (const NpcCar& c : npc_cars_)
        if (c.agent == agent) {
            if (const int k = dir_kind(c.car->dir); k == npc::kMuscle) { t.kind = uint8_t(npc::kSaloon); t.look = npc::car_look_muscle(t.look); }      // (a saloon on the wire, its look says which model)
            else if (k == npc::kJeep) { t.kind = uint8_t(npc::kSuv); t.look = npc::car_look_jeep(t.look); }      // (2026-12-05: an SUV on the wire, its look says the jeep)
            else if (k == npc::kTow) { t.kind = uint8_t(npc::kTruck); t.look = npc::kTowLook; }                   // (a truck on the wire, the recovery trucks' livery)
            else if (k == npc::kPoliceCar) t.kind = uint8_t(npc::kSaloon);      // (the police model is shown only, no kind of the wire - taken_is_sane refused the record and a towed police wreck "could not be made"; the paint's flag says police)
            else if (k == npc::kMilitaryModel || k == npc::kArmourModel) t.kind=uint8_t(npc::car_kind(t.look));
            else if (k >= 0) {
                t.kind = uint8_t(npc::car_wire_kind(k));
                t.look = npc::car_model_look(k,t.look);
            }
            // (where its body stands now - on its wheels, on the ground - rather than its lane's centre line)
            const glm::vec3 p(c.car->st.body[3]); t.p[0] = p.x; t.p[1] = p.y; t.p[2] = p.z;
        }
}

// The authority's part. `taker`: the player who gets in (this machine's id, or a client's).
// Existing take event, with a begin and finish for cars with electronic locks.
// Recheck the host's own view, proximity and elapsed time before transferring.
void VulkanEngine::npc_remote_take(const net::Event& e) {
    using namespace car_access;
    const int agent = int(e.to);
    if (agent == net::kNoTakeView) {                               // (a car of a bay: the client says which; he stands beside it, and it is taken once)
        net::NpcCarTaken t;
        t.agent = uint16_t(net::kNoTakeView); t.taker = e.from; t.yaw = e.b[0];
        t.kind = uint8_t(std::clamp(e.b[1], 0.f, 255.f)); t.look = uint8_t(std::clamp(e.b[2], 0.f, 255.f));
        for (int i = 0; i < 3; ++i) t.p[i] = e.a[i];
        const glm::vec3 at(e.a[0], e.a[1], e.a[2]);
        if (!net::taken_is_sane(t, net::kMaxCars)) return;
        for (const JeepState* c : jeep_all_) if (c && c->posed && glm::distance(glm::vec3(c->st.body[3]), at) < 1.5f) return;
        for (const auto& peer : net_->players())
            if (peer.id == e.from && peer.fresh && peer.state.health && glm::distance(glm::vec3(peer.state.px, peer.state.py, peer.state.pz), at) < kReach + 2.5f) { parked_make(t); break; }
        return;
    }
    const Target target = npc_access(agent);
    if (target.mode == Mode::Open && e.a[0] == 0.f) {
        npc_host_take(agent,e.from,false);
        return;
    }
    if (target.mode != Mode::Hackable || e.a[1] != float(target.identity)) return;
    for (const auto& peer : net_->players()) {
        if (peer.id != e.from || !peer.fresh || !peer.state.health) continue;
        const glm::vec3 p(peer.state.px,peer.state.py,peer.state.pz);
        if (glm::distance(p,npc_views_[size_t(agent)].pos) > kReach + 2.5f) break;
        if (e.a[0] == 1.f) ar_remote_[e.from] = {target,frame_clock_s_};
        else {
            auto it = ar_remote_.find(e.from);
            if (e.a[0] == 2.f && it != ar_remote_.end() && it->second.finish(target,frame_clock_s_))
                npc_host_take(agent,e.from,true);
            ar_remote_.erase(e.from);
        }
        break;
    }
}

bool VulkanEngine::npc_host_take(int agent, uint32_t taker, bool hacked) {
    const auto mode = npc_access(agent).mode;
    if (mode != car_access::Mode::Open && !(mode == car_access::Mode::Hackable && hacked)) return false;
    int sk = -1;
    const int sv = npc_service_of(agent, sk);
    if (sv == 1 ? (medic_->sim->replica() || !medic_->sim->can_take(sk)) : sv == 2 ? (quarry_->sim->replica() || !quarry_->sim->can_take(sk)) : sv == 3 ? (works_->sim->replica() || !works_->sim->can_take(sk))
                : (npc_->replica() || agent >= npc::kMaxViews || !npc_->can_take_car(agent))) return false;
    const npc::View v = npc_views_[size_t(agent)];              // (before it is let go: that moves it away)

    net::NpcCarTaken t;
    npc_taken_record(agent, t);
    t.car = uint8_t(jeep_all_.size()); t.taker = taker;
    if (sv == 3 && sk >= 2 * npc::Works::kTeams + npc::Works::kTows) {      // (a roller: its own wire kind; where it stands is the works' - its view is its driver's)
        const size_t team = size_t(sk - 2 * npc::Works::kTeams - npc::Works::kTows);
        if (!g_roller_model || team >= works_->units.size()) return false;
        const npc::Works::Car& c = works_->units[team].car[npc::Works::Roller];
        t.kind = uint8_t(npc::kRoller); t.look = 0;
        t.p[0] = c.pos.x; t.p[1] = c.pos.y; t.p[2] = c.pos.z; t.yaw = -c.yaw;
    }
    const bool ok = sv == 1 ? medic_->sim->take(sk) : sv == 2 ? quarry_->sim->take(sk) : sv == 3 ? works_->sim->take(sk) : npc_->take_car(agent);
    if (!ok) return false;
    if (!npc_car_make(t)) return false;
    // The host rules on theft once, at the successful transfer. Replays and
    // entering the same car again never create a new report.
    wanted_crime(taker,int(game::wanted::Crime::AutoTheft),{t.p[0],t.p[1],t.p[2]});
    if (net_) net_->send_event(net::pack_taken(t));
    return true;
}

// Every machine's part: the car with that number is made of a model from the pool. True when
// it is there afterwards (made now, or known already).
bool VulkanEngine::npc_car_make(const net::NpcCarTaken& t) {
    if (!net::taken_is_sane(t, net::kMaxCars) || jeep_all_.size() < 4) return false;
    if (size_t(t.car) > jeep_all_.size()) {                    // (the ones in front of it first: npc_taken_tick)
        for (const net::NpcCarTaken& w : npc_taken_wait_) if (w.car == t.car) return false;
        npc_taken_wait_.push_back(t);
        return false;
    }
    const uint16_t key = net::taken_slot_key(t, [&](int i) { return jeep_all_[size_t(i)]->net_key; });
    // A CAR'S KEY (net_state.h): a number we have already is the same car only when its key is the record's. Not so: we
    // made another car of the traffic under that number while apart from the host (playing alone, the host lost for a
    // moment) - the host's word counts: its car takes the number, ours goes to the end of the list, a car of this
    // machine only (its states carry its own key, so nobody draws them on another car).
    int displaced = -1;
    if (size_t(t.car) < jeep_all_.size()) {
        if (jeep_all_[t.car]->net_key == key) return true;        // (told again: we have it)
        const bool host_word = net_ && net_->role() == net::Role::Client;           // (a client hears this only from the host)
        if (!host_word || !(jeep_all_[t.car]->net_key & 0x8000u) || jeep_all_.size() >= size_t(net::kMaxCars)) {
            log::warnf("[jeep] the taken car number %d told is another car here (key %04X, told %04X): kept", int(t.car), unsigned(jeep_all_[t.car]->net_key), unsigned(key));
            return false;
        }
        displaced = int(t.car);
    }
    if (npc_cars_.empty()) return false;
    const bool roller = int(t.kind) == npc::kRoller;      // (2026-12-05: a road works' roller - a new copy of its model, as the bus)
    const bool bus = int(t.kind) == npc::kBus || roller;  // (use the struck shuttle itself if it is here)
    JeepState* model = roller ? ROLLER_MODEL : bus ? bus_model_ : kind_model(jeep_all_, int(t.kind));
    const int shown=npc::car_show_kind(t.look);
    if (npc::road_variant(shown) && npc::car_wire_kind(shown)==int(t.kind))
        for (auto* c:jeep_all_) if (dir_kind(c->dir)==shown) { model=c; break; }
    if (int(t.kind) == npc::kSaloon && npc::car_show_kind(t.look) == npc::kMuscle)      // (the muscle car: npc/car_kinds.h)
        for (JeepState* c : jeep_all_) if (dir_kind(c->dir) == npc::kMuscle) { model = c; break; }
    if (int(t.kind) == npc::kSuv && npc::car_show_kind(t.look) == npc::kJeep)          // (the jeep: npc/car_kinds.h kJeep)
        for (JeepState* c : jeep_all_) if (dir_kind(c->dir) == npc::kJeep) { model = c; break; }
    if (int(t.kind) == npc::kTruck && npc::car_show_kind(t.look) == npc::kTow && g_tow_model) model = TOW_MODEL;      // (a recovery truck)
    if ((t.paint & net::kTakenPolice) && g_police_model) {
        const int k=police_model_kind(t.look);
        model=k==npc::kPoliceCar ? POLICE_MODEL : static_cast<JeepState*>(g_reserve[k-npc::kMilitaryModel]);
    }
    if (!model) return false;
    const std::string& kind = model->dir;
    // the model that is shown as this very car, else a free one of its kind, else one of its kind, else any
    int pick = -1, rank = 0;
    for (size_t k = 0; k < npc_cars_.size(); ++k) {
        const NpcCar& c = npc_cars_[k];
        if (c.car->shuttle_slot >= 0 && (c.agent != int(t.agent) || !bus)) continue;
        const bool same = c.car->dir == kind;
        const int r = (same && c.agent == int(t.agent)) ? 4 : (same && c.agent < 0) ? 3 : same ? 2 : 1;
        if (r > rank) { rank = r; pick = int(k); }
    }
    const bool bay = !bus && int(t.agent) == net::kNoTakeView && rank < 3;      // (a bay's car, no spare model of its kind: a new one, so that it stays the car it was)
    if ((bus && rank != 4) || bay) {
        npc_car_add(*model);
        pick = int(npc_cars_.size()) - 1;
    }
    JeepState* J = npc_cars_[size_t(pick)].car;
    if (J->shuttle_slot >= 0) {
        if (size_t(J->shuttle_slot) < bus_shown_.size()) bus_shown_[J->shuttle_slot] = 0;
        J->shuttle_slot = -1;
        J->shuttle_hit = false;
    }
    npc_cars_.erase(npc_cars_.begin() + pick);
    if (!bus && !bay) npc_car_add(*model);    // (the pool gets another of that kind: the traffic keeps its looks)
    // (its paint: an ambulance white, a lorry orange, the military police olive - as npc_cars_place shows them)
    int sk = -1;
    const int sv = npc_service_of(int(t.agent), sk);
    const bool police = (t.paint & net::kTakenPolice) != 0;      // (the record's: a late joiner's view of that number is somebody else now)
    int ptex = -6;
    const glm::vec3 paint = bus ? glm::vec3(0.93f, 0.94f, 0.95f)
                          : npc_paint_of(t.look == npc::kTowLook ? t.look : npc::car_look(int(t.kind) % npc::kCarKinds, t.look), police, int(t.kind) == npc::kAmbulance, ptex);      // (and its finish: car_kinds.h car_finish)
    // (2026-12-14, the owner: "sometimes car colour changes when I step in": the very model this machine showed as that car
    //  keeps its paint - the record's look is the wire's, which for a car shown with a model of another kind (all of its
    //  own lent) is re-kinded and so re-painted. Painted from the record only where the car was not shown as this model)
    const bool shown_so = rank == 4 && !police && !bus;
    if (!roller && !shown_so) paint_car(jeep_draw_, *J, paint, ptex);      // (a roller keeps its model's yellow)
    if (glm::vec3 was; pkg_parked_take({ t.p[0], t.p[1], t.p[2] }, was)) paint_car(jeep_draw_, *J, was, -6);      // (it stood in a bay: gone from there, its colour kept)
    J->access = car_access::Mode::Open;       // the pool's template may have had a lock
    J->net_owner = 0; J->net_driven = false; J->net_mine = false; J->snd_running = false; J->lights_on = false; J->brake_in = 0.0f;
    // (its own work: a lorry keeps the load it had - every machine reads it from the lorries' last state)
    J->siren = false; J->tip = J->tip_want = 0.0f; J->load = 0.0f;
    if (sv == 2 && sk >= 0 && size_t(sk) < quarry_->units.size()) J->load = quarry_->units[size_t(sk)].load;
    if (sv == 1 && sk >= 0) medic_->gone[sk % npc::Medic::kFleet] = 3.0f;
    if (sv == 2 && sk >= 0) quarry_->gone[sk % npc::Quarry::kFleet] = 3.0f;
    J->door_want[0] = J->door_want[1] = 0.0f; J->door_hold = 0.0f;
    // (upright where it stands: the lean and dip it was shown with are the NPC engine's)
    const glm::vec3 p(t.p[0], t.p[1], t.p[2]);
    car_plate::assign(jeep_draw_, *J, t.agent, true);
    car_settle(*J, p, t.yaw);                                  // (on its four wheels where it stands: not at the NPC engine's height, which is the lane's)
    J->net_key = key;
    jeep_all_.push_back(J);
    if (displaced >= 0) {
        std::swap(jeep_all_[size_t(displaced)], jeep_all_.back());
        npc_taken_.erase(std::remove_if(npc_taken_.begin(), npc_taken_.end(), [&](const net::NpcCarTaken& w) { return int(w.car) == displaced; }), npc_taken_.end());
        if (jeep_ride_ == displaced) jeep_ride_ = int(jeep_all_.size()) - 1;
        log::infof("[jeep] the host's taken car number %d replaces ours (key %04X), which is number %zu now, ours alone", displaced, unsigned(jeep_all_.back()->net_key), jeep_all_.size() - 1);
    }
    npc_taken_.push_back(t);
    // (a copy of the host's world still has the car for a moment: not shown twice)
    if (npc_ && npc_->replica() && t.agent < uint32_t(npc::kMaxViews)) npc_gone_[t.agent] = 3.0f;      // (the commuters' cars too)
    log::infof("[jeep] NPC car %d (%s) at (%.1f, %.1f, %.1f) is a players' car now: number %d of %zu", int(t.agent), J->dir.c_str(), p.x, p.y, p.z, int(t.car), jeep_all_.size());
    return true;
}

// Once a frame (multiplayer.cpp): the cars that waited for the ones in front of them; and a
// second after somebody joined, every machine tells of the cars it knows - where they stand
// now - so the newcomer's list of cars is the others'.
void VulkanEngine::npc_taken_tick(float dt) {
    npc_take_asked_ = std::max(0.0f, npc_take_asked_ - dt);
    for (auto it = ar_remote_.begin(); it != ar_remote_.end();)
        if (!net_ || net_->role() != net::Role::Host || frame_clock_s_ - it->second.since > car_access::kSeconds + 2.0)
            it = ar_remote_.erase(it);
        else ++it;
    for (bool again = true; again && !npc_taken_wait_.empty();) {
        again = false;
        for (size_t i = 0; i < npc_taken_wait_.size(); ++i) {
            const net::NpcCarTaken t = npc_taken_wait_[i];
            if (size_t(t.car) > jeep_all_.size()) continue;
            npc_taken_wait_.erase(npc_taken_wait_.begin() + ptrdiff_t(i));
            npc_car_make(t);
            again = true;
            break;
        }
    }
    if (!net_) return;
    // (only the host tells: its list is THE list - a client's own, made while apart, would number other cars: A CAR'S KEY)
    if (net_->role() != net::Role::Host) { npc_taken_resend_ = -1.0f; return; }
    if (npc_taken_resend_ < 0.0f) return;
    npc_taken_resend_ -= dt;
    if (npc_taken_resend_ >= 0.0f) return;
    for (net::NpcCarTaken t : npc_taken_) {
        if (size_t(t.car) >= jeep_all_.size()) continue;
        const JeepState& J = *jeep_all_[t.car];
        const glm::vec3 p(J.st.body[3]), f = -glm::vec3(J.st.body[2]);
        t.p[0] = p.x; t.p[1] = p.y; t.p[2] = p.z; t.yaw = std::atan2(-f.x, -f.z); t.taker = 0;
        net_->send_event(net::pack_taken(t));
    }
    log::infof("[jeep] told the newcomer of %zu taken NPC cars", npc_taken_.size());
}

// VIBE_TEST_NPC_CAR=<frame>[,<throttle>[,<mode>]]: the player takes a car of the NPC world
// and drives it (tests; not with VIBE_TEST_HOLD or VIBE_TEST_JEEP).
//   mode 0  at that frame the player is put at the driver's door of the nearest NPC car that
//           stands (a parked one, or one at a pump) and presses Use;
//   mode 1  at that frame the player is put on the lane of the nearest car that drives on the
//           road, 75 m ahead of it, and stands there; when a car has stopped for him he goes to
//           its door and presses Use (whoever sits in it is put out);
//   mode 2  he is put at the door of the nearest car in a place's bay (parked_access) and presses Use.
// From then on: <throttle> (default 0.6) straight ahead. The log says each step ("[jeep] test:").
void VulkanEngine::npc_car_test(InputFrame& in) {
    static const char* spec = std::getenv("VIBE_TEST_NPC_CAR");
    if (!spec || !npc_ || !jeep_) return;
    static int at = -1, mode = 0, phase = 0;
    static float throttle = 0.6f;
    static glm::vec3 stand(0.0f);
    if (at < 0) { at = 0; std::sscanf(spec, "%d,%f,%d", &at, &throttle, &mode); }
    const float half = game::Player::kHalfExtents.y;
    auto put = [&](glm::vec3 feet) {
        player_.position = feet + glm::vec3(0.0f, half + 0.05f, 0.0f);
        player_.velocity = glm::vec3(0.0f);
        prev_player_position_ = player_.position;
    };
    // (to the driver's door of that car of the pool, and Use)
    auto take = [&](const NpcCar& c) {
        const JeepState& J = *c.car;
        glm::vec3 door = glm::vec3(J.st.body * glm::vec4(-1.75f, 0.0f, 0.15f, 1.0f));
        door.y = glm::vec3(J.st.body[3]).y;
        put(door);
        const int agent = c.agent;
        const npc::View v = npc_views_[size_t(agent)];
        int inside = 0;
        for (const npc::View& p : npc_views_) if (p.kind == npc::Kind::Person && p.hidden && int(p.car) == agent) ++inside;
        const size_t cars = jeep_all_.size();
        const bool used = jeep_use();
        log::infof("[jeep] test: at the door of NPC car %d (pose %d, %.1f m/s, %d inside) at (%.1f, %.1f, %.1f): use -> %d, driving %d, players' cars %zu -> %zu",
                   agent, int(v.pose), double(v.speed), inside, v.pos.x, v.pos.y, v.pos.z, int(used), int(jeep_driving()), cars, jeep_all_.size());
        phase = jeep_driving() ? 2 : 3;
    };
    if (mode == 2 && phase == 0) {
        ParkedCar c;
        if (int(frame_number_) < at) return;
        if (!pkg_parked(player_.position, 300.f, c)) { if (int(frame_number_) == at) log::warnf("[jeep] test: no car in a bay within 300 m"); return; }
        put(c.pos + glm::vec3(-std::cos(c.yaw), 0.f, -std::sin(c.yaw)) * 1.75f);
        const size_t cars = jeep_all_.size();
        const bool used = jeep_use();
        log::infof("[jeep] test: a bay's car (kind %d) at (%.1f, %.1f, %.1f): use -> %d, players' cars %zu -> %zu", c.kind, c.pos.x, c.pos.y, c.pos.z, int(used), cars, jeep_all_.size());
        phase = 2;
        return;
    }
    if (phase == 0 && int(frame_number_) >= at) {
        const glm::vec3 eye = player_.eye_position();
        const NpcCar* best = nullptr; float bd = 1e9f;
        for (const NpcCar& c : npc_cars_) {
            if (c.agent < 0 || !c.car->posed || size_t(c.agent) >= npc_views_.size()) continue;
            const npc::View& v = npc_views_[size_t(c.agent)];
            if (mode == 0 && npc_access(c.agent,c.car).mode != car_access::Mode::Open) continue;
            if (mode == 0 ? !(v.pose == npc::Pose::Park && std::abs(v.speed) < 0.1f) : !(v.pose == npc::Pose::Drive && v.speed > 8.0f)) continue;
            const float d = glm::distance(v.pos, eye);
            if (d < bd) { bd = d; best = &c; }
        }
        if (!best) { if (int(frame_number_) == at) log::warnf("[jeep] test: no NPC car %s near the player yet", mode == 0 ? "that stands" : "that drives"); if (int(frame_number_) > at + 1200) phase = 3; return; }
        if (mode == 0) { take(*best); return; }
        // on its lane, 75 m ahead of it
        const npc::View& v = npc_views_[size_t(best->agent)];
        float d = 0.0f, h = 0.0f, s = 0.0f;
        glm::vec3 c0; glm::vec2 dir;
        if (!highway::nearest(v.pos.x, v.pos.z, 30.0f, d, h, s) || !highway::point_along(s, c0, dir)) return;      // (not on the road just now: next frame)
        const float sgn = glm::dot(dir, glm::vec2(std::sin(v.yaw), -std::cos(v.yaw))) >= 0.0f ? 1.0f : -1.0f;
        const float len = std::max(highway::course_length(), 1.0f);
        if (!highway::point_along(std::fmod(s + sgn * 75.0f + len, len), c0, dir)) return;
        dir *= sgn;
        stand = c0 + glm::vec3(-dir.y, 0.0f, dir.x) * 1.9f;
        put(stand);
        log::infof("[jeep] test: standing on the lane at (%.1f, %.1f, %.1f), %.0f m ahead of NPC car %d that drives at %.1f m/s", stand.x, stand.y, stand.z, double(glm::distance(stand, v.pos)), best->agent, double(v.speed));
        phase = 1;
        return;
    }
    if (phase == 1) {
        put(stand);
        in.fwd = in.back = in.left = in.right = in.jump = false; in.move_x = in.move_y = 0.0f;
        for (const NpcCar& c : npc_cars_) {
            if (c.agent < 0 || !c.car->posed || size_t(c.agent) >= npc_views_.size()) continue;
            const npc::View& v = npc_views_[size_t(c.agent)];
            const float d = glm::distance(v.pos, stand);
            if (frame_number_ % 60 == 0 && d < 120.0f) log::infof("[jeep] test: NPC car %d is %.1f m from the player, %.1f m/s", c.agent, double(d), double(v.speed));
            if (d < 14.0f && std::abs(v.speed) < 0.3f && npc_access(c.agent,c.car).mode == car_access::Mode::Open) { log::infof("[jeep] test: NPC car %d stopped %.1f m from the player", c.agent, double(d)); take(c); return; }
        }
        if (int(frame_number_) > at + 2400) { log::warnf("[jeep] test: no car stopped for the player"); phase = 3; }
        return;
    }
    if (phase == 2 && jeep_driving()) {
        in.move_y = throttle; in.move_x = 0.0f;
        if (frame_number_ % 60 == 0) {
            const glm::vec3 p(jeep_->st.body[3]);
            log::infof("[jeep] test: driving the taken car (%s): at (%.1f, %.1f, %.1f), %.1f m/s", jeep_->dir.c_str(), p.x, p.y, p.z, double(glm::length(jeep_->st.velocity)));
        }
    }
}

// A VEHICLE'S OWN WORK (2026-12-01, "drive every car"). The driver of a players' ambulance switches its siren
// and light bar with the vehicle function key, G (Action::Vehicle; police_place / siren_audio_tick show them for every players' car whose `siren` is on);
// the driver of a players' tipper raises and lowers its body with the same key - up in 6 s, down in 8 s, as the quarry's
// lorries do (npc/quarry.cpp Tip), only while it stands or creeps - and the load it was taken with pours out
// of the tail once the body is past half-way (grit and dust, as at a drop). Every machine sees both through
// net::CarState::extra. Hooks: VIBE_TEST_CAR_WORK=<frame>: at that frame the driven car's siren goes on / its
// body goes up (tests).
void VulkanEngine::car_work_tick(JeepState& J, float dt, bool driven, bool key) {
    const int kind = dir_kind(J.dir);
    if (driven) {
        if (key && !J.prev_g) {
            if (kind == npc::kAmbulance) J.siren = !J.siren;
            if (kind == npc::kTipper) J.tip_want = J.tip_want > 0.5f ? 0.0f : 1.0f;
        }
        J.prev_g = key;
        if (static const int at = std::getenv("VIBE_TEST_CAR_WORK") ? std::atoi(std::getenv("VIBE_TEST_CAR_WORK")) : -1; at >= 0 && int(frame_number_) == at) {
            if (kind == npc::kAmbulance) J.siren = true;
            if (kind == npc::kTipper) J.tip_want = 1.0f;
            log::infof("[car-work] test: %s - siren %d, body up %d, load %.2f", J.dir.c_str(), int(J.siren), int(J.tip_want > 0.5f), double(J.load));
        }
    }
    if (kind != npc::kTipper) { J.tip = J.tip_want = 0.0f; return; }
    const float sp = glm::length(J.st.velocity);
    if (J.tip_want > J.tip && sp < 2.0f) J.tip = std::min(J.tip_want, J.tip + dt / 6.0f);
    else if (J.tip_want < J.tip) J.tip = std::max(J.tip_want, J.tip - dt / 8.0f);
    if (J.tip > 0.5f && J.load > 0.0f) {
        const float was = J.load;
        J.load = std::max(0.0f, J.load - dt / 8.0f * glm::smoothstep(0.5f, 0.9f, J.tip));
        // (what pours: grit off the tail, dust where it lands - the lorries' own look, quarry.cpp)
        const glm::mat4& B = J.st.body;
        const glm::vec3 f = -glm::vec3(B[2]);
        static float acc = 0.0f;
        if (const uint32_t cnt = gpup::take_rate(acc, 120.0f * (was - J.load > 0.0f ? 1.0f : 0.0f), dt)) {
            gpup::Burst b; b.kind = gpup::Debris; b.count = cnt;
            b.pos = glm::vec3(B[3]) - f * 3.9f + glm::vec3(0.0f, 1.2f, 0.0f); b.pos_jit = glm::vec3(0.9f, 0.25f, 0.3f);
            b.vel = -f * 1.4f + glm::vec3(0.0f, -0.5f, 0.0f); b.vel_jit = 0.7f;
            b.size = 0.035f; b.size_jit = 0.5f; b.life = 2.5f; b.life_jit = 0.4f;
            b.color = glm::vec3(0.62f, 0.50f, 0.36f); b.opacity = 1.0f;
            b.floor_y = people_ground(b.pos.x, b.pos.z) - 0.02f;
            gpup::emit(b);
        }
        if (J.load <= 0.0f) log::infof("[car-work] %s: the load is out", J.dir.c_str());
    }
}

// VIBE_TEST_ENTER=<kind>[,<frame>[,<throttle>[,<frames>]]] (tests: "drive every car"). kind: car (a car of the
// NPC world's traffic or the station's), commuter (a commuter's car that is parked), ambulance, tipper, bus,
// police selects a stopped patrol car. At
// <frame> (300) the player is put 9 m beside the nearest vehicle of that kind that stands (anywhere in the
// world), 70 frames later at its driver's door, and presses Use (the whole way in: car_entry.cpp); once at the
// wheel he drives <throttle> (0.7) straight on for <frames> (300) frames - an ambulance with its siren on, a
// tipper then stops and raises its body. The log says each step ("[enter]") and at the end "[enter] OK <kind>"
// or "[enter] FAIL <kind>: why". Run without VIBE_TEST_HOLD (it pins the player).
void VulkanEngine::npc_enter_test(InputFrame& in) {
    static const char* spec = std::getenv("VIBE_TEST_ENTER");
    if (!spec || !npc_ || !jeep_) return;
    static std::string kind;
    static int at = 300, phase = 0, target = -1, t0 = 0, drive_n = 300;
    static float throttle = 0.7f, top = 0.0f;
    static glm::vec3 start(0.0f);
    if (kind.empty()) {
        char k[32] = {};
        std::sscanf(spec, "%31[^,],%d,%f,%d", k, &at, &throttle, &drive_n);
        kind = k[0] ? k : "car";
    }
    if (phase >= 4) return;
    const float half = game::Player::kHalfExtents.y;
    auto put = [&](glm::vec3 feet) {
        player_.position = feet + glm::vec3(0.0f, half + 0.05f, 0.0f);
        player_.velocity = glm::vec3(0.0f);
        prev_player_position_ = player_.position;
        globe_moved_player_ = true;
    };
    auto fail = [&](const char* why) { log::warnf("[enter] FAIL %s: %s", kind.c_str(), why); phase = 4; };
    auto is_kind = [&](size_t i) {
        const npc::View& v = npc_views_[i];
        if (v.kind != npc::Kind::Car || v.hidden) return false;
        int k = -1;
        const int sv = npc_service_of(int(i), k);
        if (kind == "bus") return (v.style & npc::kCarBus) != 0;
        if (v.style & npc::kCarBus) return false;
        if (kind == "ambulance") return sv == 1;
        if (kind == "tipper") return sv == 2;
        if (kind == "arhack") return v.pose == npc::Pose::Park;
        if (kind == "commuter") return i >= size_t(npc::kMaxAgents) && i < size_t(npc::kMaxViews) && v.pose == npc::Pose::Park;
        if (kind == "police") return i < size_t(npc::kMaxAgents) && (v.style & npc::kCarPolice) != 0;
        if (v.style & npc::kCarPolice) return false;
        return i < size_t(npc::kMaxAgents);
    };
    if (phase == 0) {
        if (int(frame_number_) < at) return;
        const glm::vec3 eye = player_.eye_position();
        int best = -1; float bd = 1e18f;
        for (size_t i = 0; i < npc_views_.size(); ++i) {
            if (!is_kind(i) || std::abs(npc_views_[i].speed) > 0.1f) continue;
            if (npc_access(int(i)).mode != (kind == "arhack" ? car_access::Mode::Hackable : car_access::Mode::Open)) continue;
            const float d = glm::distance(npc_views_[i].pos, eye);
            if (d < bd) { bd = d; best = int(i); }
        }
        if (best < 0) { if (int(frame_number_) == at) log::infof("[enter] no %s that stands yet - waiting", kind.c_str()); if (int(frame_number_) > at + 1800) fail("none stood anywhere"); return; }
        target = best; t0 = int(frame_number_);
        const npc::View& v = npc_views_[size_t(best)];
        const glm::vec3 left(-std::cos(v.yaw), 0.0f, -std::sin(v.yaw));
        glm::vec3 p = v.pos + left * 9.0f;
        p.y = people_ground(p.x, p.z);
        put(p);
        player_.yaw = std::atan2(-left.x, left.z);
        log::infof("[enter] %s: view %d at (%.1f, %.1f, %.1f), %.0f m away - the player is put 9 m beside it", kind.c_str(), best, v.pos.x, v.pos.y, v.pos.z, double(bd));
        phase = 1;
        return;
    }
    // VIBE_TEST_ENTER_FRAMES=<prefix>: pictures <prefix>_before.png (seen from 9 m, before the door), _in.png (at the
    // wheel) and _away.png, and the model's paint logged before and after ("[enter] paint") - the car stepped into keeps its look
    static const char* frames = std::getenv("VIBE_TEST_ENTER_FRAMES");
    auto paint_of = [&](const JeepState& J, const char* when) {
        for (size_t i = 0; i < J.n_parts(); ++i) if (J.painted[i]) { const auto& g = jeep_draw_[J.draw_first + i];
            log::infof("[enter] paint %s: %s model %p tint (%.3f, %.3f, %.3f) finish %d", when, J.dir.c_str(), (const void*)&J, double(g.tint.x), double(g.tint.y), double(g.tint.z), int(g.tex_albedo)); return; }
    };
    auto shot = [&](const char* tag) { if (frames && pending_screenshot_path_.empty()) pending_screenshot_path_ = std::string(frames) + "_" + tag + ".png"; };
    if (phase == 1) {
        in.fwd = in.back = in.left = in.right = in.jump = false; in.move_x = in.move_y = 0.0f;
        if (int(frame_number_) == t0 + 60) { shot("before"); for (const NpcCar& c : npc_cars_) if (c.agent == target) paint_of(*c.car, "before"); }
        if (int(frame_number_) < t0 + 70) return;
        const NpcCar* nc = nullptr;
        for (const NpcCar& c : npc_cars_) if (c.agent == target && c.car->posed) { nc = &c; break; }
        if (kind == "bus") {             // (no lent model: bus_place draws its view - to its left side by the driver's seat)
            const npc::View& v = npc_views_[size_t(target)];
            if (v.hidden || std::abs(v.speed) > npc::kTakeSpeed) { if (int(frame_number_) > t0 + 600) fail("the bus drove off"); else { phase = 0; at = int(frame_number_); } return; }
            const glm::vec3 f(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)), left(-std::cos(v.yaw), 0.0f, -std::sin(v.yaw));
            glm::vec3 door = v.pos + left * 2.0f + f * 3.4f;
            door.y = people_ground(door.x, door.z);
            put(door);
            player_.yaw = std::atan2(-left.x, left.z);
            int riders = 0;
            for (const npc::View& p : npc_views_) if (p.kind == npc::Kind::Person && !p.hidden && p.pose == npc::Pose::Sit && glm::distance(p.pos, v.pos) < 5.0f) ++riders;
            const size_t cars = jeep_all_.size();
            const bool used = jeep_use();
            log::infof("[enter] bus: at its driver's side, view %d at (%.1f, %.1f, %.1f), about %d riders seated: use -> %d, players' cars %zu -> %zu, getting in %d", target, v.pos.x, v.pos.y, v.pos.z,
                       riders, int(used), cars, jeep_all_.size(), int(car_entry_busy()));
            if (jeep_all_.size() == cars && !jeep_driving()) { fail("not taken"); return; }
            phase = 2; t0 = int(frame_number_);
            return;
        }
        if (!nc) { if (int(frame_number_) > t0 + 400) fail("no model was lent to it (not drawn)"); return; }
        const JeepState& J = *nc->car;
        glm::vec3 door = glm::vec3(J.st.body * glm::vec4(J.exit_left, 1.0f));
        door.y = people_ground(door.x, door.z);
        put(door);
        const glm::vec3 to = glm::vec3(J.st.body[3]) - door;
        player_.yaw = std::atan2(to.x, -to.z);
        if (kind == "arhack") {   // VIBE_TEST_AR=hold,first,last sends the normal bound action
            player_.pitch = -.4f;
            phase = 2;
            t0 = int(frame_number_);
            log::infof("[enter] AR at the door of NPC %d at frame %d",target,t0);
            return;
        }
        const size_t cars = jeep_all_.size();
        const bool used = jeep_use();
        log::infof("[enter] %s: at the door of view %d (%s) at (%.1f, %.1f, %.1f): use -> %d, players' cars %zu -> %zu, getting in %d", kind.c_str(), target, J.dir.c_str(),
                   door.x, door.y, door.z, int(used), cars, jeep_all_.size(), int(car_entry_busy()));
        if (jeep_all_.size() == cars && !jeep_driving()) { fail("not taken (it moved, or is not takeable)"); return; }
        phase = 2; t0 = int(frame_number_);
        return;
    }
    if (phase == 2) {                            // (getting in: the sequence runs)
        if (jeep_driving() && !car_entry_busy()) {
            const int took = int(frame_number_) - t0;
            start = glm::vec3(jeep_->st.body[3]); t0 = int(frame_number_); top = 0.0f;
            if (dir_kind(jeep_->dir) == npc::kAmbulance) jeep_->siren = true;
            log::infof("[enter] %s: at the wheel of %s (%d frames to get in), entry variant %d, mass %.0f kg, %zu gears, %s", kind.c_str(), jeep_->dir.c_str(), took,
                       jeep_->entry_variant, double(jeep_->tune.mass), jeep_->tune.gears.size(), jeep_->tune.cage ? "driven by its cage" : "rigid");
            phase = 3;
            paint_of(*jeep_, "at the wheel");
        } else if (int(frame_number_) > t0 + 900) fail("never got to the wheel");
        return;
    }
    // phase 3: away
    const int n = int(frame_number_) - t0;
    if (n == 3) {
        shot("in");
        if (kind == "police" && pending_screenshot_path_.empty())
            if (const char* path = std::getenv("VIBE_TEST_ENTER_SHOT")) pending_screenshot_path_ = path;
    }
    if (n == 90) shot("away");
    const float sp = glm::length(jeep_->st.velocity);
    top = std::max(top, sp);
    const bool tipper = dir_kind(jeep_->dir) == npc::kTipper;
    if (n < drive_n) in.move_y = throttle;
    else { in.move_y = 0.0f; in.jump = true; if (tipper && n == drive_n + 60) jeep_->tip_want = 1.0f; }
    if (n == 0 && kind == "bus") {      // (its riders: out by the door when it was taken - npc::World::take_car)
        int sat = 0, close_by = 0;
        for (const npc::View& p : npc_views_) if (p.kind == npc::Kind::Person && !p.hidden && glm::distance(p.pos, start) < 12.0f) { ++close_by; if (p.pose == npc::Pose::Sit) ++sat; }
        log::infof("[enter] bus: people within 12 m of it now %d, of them seated %d", close_by, sat);
    }
    if (n % 60 == 0) log::infof("[enter] %s: driving %s, %.1f m/s, %.1f m from the start, lights %d, siren %d, body %.2f, load %.2f", kind.c_str(), jeep_->dir.c_str(), double(sp),
                                double(glm::distance(glm::vec3(jeep_->st.body[3]), start)), int(jeep_->lights_on), int(jeep_->siren), double(jeep_->tip), double(jeep_->load));
    if (n >= drive_n + (tipper ? 480 : 60)) {
        const float moved = glm::distance(glm::vec3(jeep_->st.body[3]), start);
        if (moved > 3.0f) log::infof("[enter] OK %s: %s drove %.1f m, top speed %.1f m/s%s", kind.c_str(), jeep_->dir.c_str(), double(moved), double(top), tipper ? (jeep_->tip > 0.6f ? ", its body up" : ", its body did not go up") : "");
        else fail("at the wheel but it did not move");
        phase = 4;
    }
}

void VulkanEngine::npc_cars_init() {
    if (jeep_all_.size() < 2 || std::getenv("VIBE_NO_NPC")) return;
    // Share each traffic class's existing budget across the bodies available on this map.
    auto lend_models = [&](JeepState& base, int kind, int n, bool parked) {
        auto copies = [&](JeepState& car, int count) {
            for (int i=0; i<count; ++i) {
                npc_car_add(car);
                npc_cars_.back().still=parked;
            }
        };
        for (const auto& variant : npc::kRoadVariants) {
            if (variant.wire!=kind || n<2) continue;
            const int model=npc::road_model(variant.dir);
            for (auto* c : jeep_all_) if (dir_kind(c->dir)==model) {
                const int count=std::max(1,(n+variant.period/2)/variant.period);
                copies(*c,count);
                n-=count;
                break;
            }
        }
        copies(base,n);
    };
    for (int k = 0; k < npc::kCarKinds; ++k) {
        JeepState* m = kind_model(jeep_all_, k);
        if (!m) continue;
        if (k == npc::kBus) continue;                       // (the shuttle bus is drawn by bus_place; its car model is bus_model_)
        static const int pool = std::getenv("VIBE_NPC_CAR_POOL") ? std::atoi(std::getenv("VIBE_NPC_CAR_POOL")) : 40;      // (for cars that move: 26 until 2026-12-01; the cars that stand have a pool of their own, below)
        int n = std::max(2, (int(npc::kCarKind[k].share) * pool + 50) / 100);
        if (k == npc::kAmbulance) n = dir_kind(m->dir) == npc::kAmbulance ? npc::Medic::kFleet : 0;      // (the hospital's fleet, all of it may stand in sight: npc/medic.h)
        if (k == npc::kTipper) n = dir_kind(m->dir) == npc::kTipper ? npc::Quarry::kFleet + npc::Works::kTeams : 0;           // (the quarry's lorries, all of them may be in sight: npc/quarry.h)
        lend_models(*m,k,n,false);
    }
    // (the muscle car: the model of a quarter of the saloons - npc/car_kinds.h car_show_kind)
    JeepState* mm = nullptr;
    for (JeepState* c : jeep_all_) if (dir_kind(c->dir) == npc::kMuscle) { mm = c; break; }
    for (int i = 0; mm && i < 3; ++i) npc_car_add(*mm);
    // (2026-12-05: the jeep - a third of the SUVs - and the depot's recovery trucks: npc/car_kinds.h kJeep, kTow)
    JeepState* jm = nullptr;
    for (JeepState* c : jeep_all_) if (dir_kind(c->dir) == npc::kJeep) { jm = c; break; }
    for (int i = 0; jm && i < 3; ++i) npc_car_add(*jm);
    for (int i = 0; g_tow_model && i < npc::Works::kTows; ++i) npc_car_add(*TOW_MODEL);
    for (JeepState* c : jeep_all_) if (c->dir == "assets/crashtender") {
        for (int i=0; i<npc::FireService::fleet; ++i) npc_car_add(*c);
        break;
    }
    for (int i = 0; g_police_model && i < kPolicePool; ++i) npc_car_add(*POLICE_MODEL);      // (2026-12-10: the police cars - the traffic's two, the hunt's added ones: wanted_world.cpp kMaxAdded)
    for (auto* m : g_reserve) if (m)
        for (int i=0;i<2;++i) npc_car_add(*static_cast<JeepState*>(m));
    // THE CARS THAT STAND (2026-12-01: the commuters fill the tower's car park - npc/commute.h): a pool of its own,
    // lent only to NPC cars that are parked. Such a car is posed once when it is lent (on its four wheels) and then
    // left alone: its parts keep their matrices (this frame's = last frame's: no motion), go through the mesh-part
    // path like every part (culled on the GPU, levels of detail made beforehand, batched draws), and nothing of it is
    // worked out per frame. VIBE_NPC_PARKED_POOL=<n> (150).
    {
        static const int parked = std::getenv("VIBE_NPC_PARKED_POOL") ? std::atoi(std::getenv("VIBE_NPC_PARKED_POOL")) : 150;
        for (int k = 0; k < npc::kCarKinds; ++k) {
            JeepState* m = kind_model(jeep_all_, k);
            if (!m || k == npc::kAmbulance || k == npc::kTruck || k == npc::kTipper || k == npc::kBus) continue;
            const int n = std::max(2, (int(npc::kCarKind[k].share) * parked + 50) / 100);
            lend_models(*m,k,n,true);
        }
        for (int i = 0; mm && i < 6; ++i) { npc_car_add(*mm); npc_cars_.back().still = true; }
        for (int i = 0; jm && i < 8; ++i) { npc_car_add(*jm); npc_cars_.back().still = true; }
    }
    police_init();                          // (the light bars of the police cars among them)
}

// One more car without physics in the pool lent to the NPC cars: a copy of a loaded kind (the
// same meshes, its own place). Also called when one of the pool became a players' car.
void VulkanEngine::npc_car_add(const JeepState& T) {
    {
        JeepState* c = new JeepState();
        c->loaded = true; c->dir = T.dir; c->tune = T.tune;
        c->head[0] = T.head[0]; c->head[1] = T.head[1]; c->tail[0] = T.tail[0]; c->tail[1] = T.tail[1];
        c->kind = T.kind; c->wheel_hub = T.wheel_hub; c->painted = T.painted; c->local = T.local; c->spots = T.spots; c->lamp_has_brake = T.lamp_has_brake;
        c->hip = T.hip; c->legs = T.legs; c->rim_r = T.rim_r;
        c->door_open_rad = T.door_open_rad; c->door_top[0] = T.door_top[0]; c->door_top[1] = T.door_top[1]; c->entry_variant = T.entry_variant; c->entry_handle_up = T.entry_handle_up; c->entry_t_in = T.entry_t_in; c->lean_rad = T.lean_rad; c->lean_out = T.lean_out;
        c->pedal = T.pedal; c->foot_rest = T.foot_rest; c->floor_y = T.floor_y; c->back_deg = T.back_deg; c->has_feet = T.has_feet;
        c->n_body = T.n_body; c->n_wheel = T.n_wheel; c->n_steer = T.n_steer;
        for (int sd = 0; sd < 2; ++sd) { c->n_door[sd] = T.n_door[sd]; c->door_hinge[sd] = T.door_hinge[sd]; }
        for (int p = 0; p < car_damage::kPieces; ++p) { c->n_piece[p] = T.n_piece[p]; c->n_cap[p] = T.n_cap[p]; c->piece_lo[p] = T.piece_lo[p]; c->piece_hi[p] = T.piece_hi[p]; }
        for (int w = 0; w < 6; ++w) { c->n_win[w] = T.n_win[w]; c->win_host[w] = T.win_host[w]; c->win_lo[w] = T.win_lo[w]; c->win_hi[w] = T.win_hi[w]; }
        for (int w = 0; w < 4; ++w) c->wheel_pos[w] = T.wheel_pos[w];
        c->wheel_radius = T.wheel_radius; c->wheel_width = T.wheel_width; c->rear_lift = T.rear_lift; c->eye_up = T.eye_up;
        c->seat = T.seat; c->steering_hub = T.steering_hub; c->steering_tilt = T.steering_tilt;
        c->boxes = T.boxes;
        c->n_xaxle = T.n_xaxle; c->n_xwheel = T.n_xwheel; c->n_front = T.n_front; c->front_pivot = T.front_pivot;   // (machines: state/jeep.h)
        c->xaxle_dz[0] = T.xaxle_dz[0]; c->xaxle_dz[1] = T.xaxle_dz[1];
        c->net_owner = ~0u;                                   // (so that its brake lights work: braking())
        c->draw_first = jeep_draw_.size();
        const size_t parts = T.n_parts();
        for (size_t i = 0; i < parts; ++i) { CastleMeshGpu g = jeep_draw_[T.draw_first + i]; jeep_draw_.push_back(g); }
        car_damage_restore(T, c->draw_first);      // (a copy of a damaged car: the kind's own meshes, not its bent ones)
        NpcCar nc; nc.car = c;
        npc_cars_.push_back(nc);
        jeep_park(*c, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
        c->posed = false;
    }
}

void VulkanEngine::npc_cars_place(const std::vector<npc::View>& views, float dt, float sim_rate) {
    if (story_active()) {                  // (a story scene's bus on rails: one more bus view - story/story.cpp)
        std::vector<npc::View> with = views;
        story_bus_views(with);
        bus_place(with, dt);
    } else
    bus_place(views, dt);
    if (npc_cars_.empty()) return;
    const glm::vec3 eye = player_.eye_position();
    constexpr float kReach = 700.0f;
    // ---- which NPC cars are shown: those lent a car already (while in reach), then the nearest
    const auto want = npc::car_pool::requests(views, eye, kReach, bus_model_ != nullptr);
    // (a car that stands: parked, not rolling - the pool of the cars that stand is lent to it; npc_cars_init)
    auto standing = [](const npc::View& v) { return v.pose == npc::Pose::Park && std::abs(v.speed) < 0.05f && !(v.style & npc::kCarCarried); };      // (one on a recovery truck's bed moves with it: npc.h kCarCarried)
    auto wanted = [&](int agent) { for (const auto& w : want) if (w.agent == agent) return true; return false; };
    // (2026-12-01: a model with a dead body in it - ragdoll.cpp corpse_obstacles, the body's pelvis held to
    //  the car under key 1000 + its place in npc_cars_ - is not let go nor swapped for another while the body
    //  is there: the model went under the ground or to another car and the body stayed in the air)
    auto holds_body = [&](size_t k) {
        for (const Corpse& b : corpses_) if (b.rag && b.car_pin && (b.car_pin & ~0x40000000u) == 1000u + uint32_t(k)) return true;
        return false;
    };
    for (size_t k = 0; k < npc_cars_.size(); ++k) {
        NpcCar& c = npc_cars_[k];
        if (c.agent >= 0 && c.agent < int(views.size()) && !views[size_t(c.agent)].hidden && holds_body(k)) continue;
        const bool changed = c.agent >= 0 && c.agent < int(views.size()) &&
            (((c.car->shuttle_slot >= 0) != bool(views[size_t(c.agent)].style & npc::kCarBus)) ||
             ((c.car->dir=="assets/crashtender") != (views[size_t(c.agent)].look==npc::kFireLook)) ||
             ((views[size_t(c.agent)].style & npc::kCarPolice) && g_police_model &&
              dir_kind(c.car->dir)!=police_model_kind(views[size_t(c.agent)].look)));
        // (2026-12-14: a parked car that drives off - a commuter backing out of its bay - keeps the model it stood as:
        //  that model joins the moving pool and a free one of it takes its place among the standing. Before, the model
        //  was let go and another picked - its dents reset, and of another kind when its own were all lent: "cars
        //  change when pedestrians step in". npc/car_pool.h)
        if (!changed && c.agent >= 0 && c.still && c.agent < int(views.size()) && wanted(c.agent) && !standing(views[size_t(c.agent)]) && !(views[size_t(c.agent)].style & npc::kCarCarried)) {
            const int other = npc::car_pool::hand_over_to_moving(npc_cars_, k, [](const NpcCar& e) { return e.car->dir; },
                [](const NpcCar& e) { return e.car->shuttle_slot < 0; });
            if (std::getenv("VIBE_LOG_COMMUTE") || std::getenv("VIBE_TRACE_CAR"))
                log::infof("[carpool] NPC car %d drives off: model %zu (%s) kept, model %d to the standing pool", c.agent, k, c.car->dir.c_str(), other);
            c.roll = 0.0f; c.pitch = 0.0f; c.steer = 0.0f; c.last_speed = 0.0f;      // (roll was the standing pool's "laid the simple way" flag)
            continue;
        }
        if (c.agent >= 0 && (changed || !(c.agent < int(views.size()) && wanted(c.agent)) || (c.still && !standing(views[size_t(c.agent)]) && !(views[size_t(c.agent)].style & npc::kCarCarried)))) {      // (a wreck's model goes up onto the truck with it: works_world.cpp)
            if (!changed) live_release_car(*c.car,c.agent);
            if (net_) net_->traffic().release(c.agent);
            if (cars_x_) cars_x_->tilt.erase(c.car);
            c.agent = -1;
            if (c.car->shuttle_slot >= 0) {
                c.car->shuttle_hit = false;
                cars_x_->tilt.erase(c.car);
            }
            c.car->snd_running = false;
            jeep_park(*c.car, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
            c.car->posed = false;
        }
    }
    vibe::fn_part([&] {
    for (const auto& w : want) {
        bool has = false;
        for (const NpcCar& c : npc_cars_) if (c.agent == w.agent) {
            c.car->shuttle_slot = w.shuttle_slot;
            has = true;
            break;
        }
        if (has) continue;
        // a free car, of the kind its look asks for if there is one
        const npc::View& v = views[size_t(w.agent)];
        const bool shuttle = w.shuttle_slot >= 0;
        const int wanted = npc::car_show_kind(v.look);
        int pick = -1, best = -1;
        for (size_t k = 0; k < npc_cars_.size(); ++k) {
            if (npc_cars_[k].agent >= 0 || (npc_cars_[k].car->shuttle_slot >= 0) != shuttle) continue;
            if (shuttle) { pick = int(k); break; }
            if (npc_cars_[k].still && !standing(v)) continue;      // (one that moves: only the pool for cars that move)
            if (npc_cars_[k].car->dir=="assets/crashtender") {
                if (v.look==npc::kFireLook) { pick=int(k); break; }
                continue;
            }
            if (v.look==npc::kFireLook) continue;
            const int model=dir_kind(npc_cars_[k].car->dir);
            if ((model == npc::kAmbulance) != (npc::car_kind(v.look) == npc::kAmbulance)) continue;
            if ((v.style & npc::kCarPolice) && g_police_model) {
                if (model==police_model_kind(v.look)) { pick=int(k); break; }
                continue;
            }
            if (model==npc::kPoliceCar || model==npc::kMilitaryModel || model==npc::kArmourModel) continue;
            if ((model == npc::kTipper) != (npc::car_kind(v.look) == npc::kTipper)) continue;
            if ((model == npc::kTow) != (wanted == npc::kTow)) continue;
            // Keep parked cars in their own pool. Prefer an exact body, then a sibling
            // with the same traffic dimensions, before borrowing another class.
            const int score = (npc_cars_[k].still == standing(v) ? 3 : 0)
                + (model == wanted ? 2 : npc::car_wire_kind(model) == npc::car_kind(v.look) ? 1 : 0);
            if (score > best) { best = score; pick = int(k); }
            if (score == 5) break;
        }
        // Route and airport buses use the truck look byte. They always need their own
        // full-length chassis, even if the ordinary traffic pool is exhausted.
        if (pick<0 && (v.style & npc::kCarPolice) && police_model_kind(v.look)!=npc::kPoliceCar) {
            pick=int(npc_cars_.size());
            npc_car_add(*static_cast<JeepState*>(g_reserve[police_model_kind(v.look)-npc::kMilitaryModel]));
        }
        if (pick < 0 && shuttle) {
            pick = int(npc_cars_.size());
            npc_car_add(*bus_model_);
        }
        if (pick < 0) continue;                                // (all of its sort lent: the far ones are not shown)
        NpcCar& c = npc_cars_[size_t(pick)];
        c.car->shuttle_slot = w.shuttle_slot;
        if (net_) net_->traffic().release(w.agent);
        if (cars_x_) cars_x_->tilt.erase(c.car);
        c.agent = w.agent; c.roll = 0.0f; c.pitch = 0.0f; c.steer = 0.0f; c.last = v.pos; c.last_yaw = v.yaw; c.last_speed = v.speed;
        car_damage_reset(*c.car);                              // (the model lent to another car: the last one's shot damage is not its - car_shot.cpp)
        car_plate::assign(jeep_draw_, *c.car, uint16_t(w.agent), true);
        c.car->snow = (v.pose == npc::Pose::Drive && std::abs(v.speed) > 2.0f) ? 0.0f : 1.0f;      // (one that is under way has driven its snow off)
        c.car->posed = false;                                  // (it jumps there: no motion from where it was)
        int ptex = -6;      // (the military police: olive drab, matte; an ambulance white; the finish: car_kinds.h car_finish)
        const glm::vec3 paint = v.look==npc::kFireLook ? glm::vec3(.76f,.028f,.012f) :
            shuttle ? glm::vec3(.93f,.94f,.95f) : npc_paint_of(v.look, (v.style & npc::kCarPolice) != 0, (v.style & npc::kCarAmbulance) != 0, ptex);
        paint_car(jeep_draw_, *c.car, paint, ptex);
    }
    });
    // The local model can be absent for the entire crash. Restore the
    // current shell once per assignment or revision without a new impact.
    if (net_ && cdmg_ && !net_->traffic().empty()) vibe::fn_part([&] {
        auto& traffic = net_->traffic();
        for (const NpcCar& c : npc_cars_) {
            if (c.agent < 0 || !c.car || size_t(c.agent) >= views.size()) continue;
            const auto& v = views[c.agent];
            auto* entry = traffic.find(c.agent,v.look);
            if (!entry || entry->applied == c.car || (v.style & npc::kCarCarried)) continue;
            if (traffic.recording(c.agent)) { entry->applied = c.car; continue; }
            auto* damage = cdmg_->car(*c.car,true);
            if (!damage) continue;
            const auto& s = entry->shape;
            auto next = damage->st;
            uint8_t ignored = 0;
            if (!car_damage::decode(s.bytes.data(),s.bytes.size(),ignored,next)) {
                entry->applied = c.car;
                continue;
            }
            const float age = s.elapsed(uint32_t(net_->session_ms()));
            if (next.fire != crashfx::kNoFire) {
                next.fire_age += age;
                next.fire = uint8_t(crashfx::fire_look(next.fire_age,next.fire_total).stage);
            }
            if (!c.car->posed || age > .35f) {
                damage->lost_seen = next.lost;
                damage->windows_seen = next.windows;
                damage->exploded_seen = next.exploded;
                damage->fire_decided = true;
            }
            if (!damage->st.same_body_mesh(next)) ++damage->changes;
            damage->st = std::move(next);
            damage->placed_dirty = true;
            if (cars_x_ && s.lying) {
                auto& tilt = cars_x_->tilt[c.car];
                float hx,z0,z1;
                c.car->body_box(hx,z0,z1);
                tilt.zmid = .5f*(z0+z1);
                tilt.c.mass = c.car->tune.mass;
                tilt.c.com_h = c.car->tune.com_height;
                tilt.c.half_track = .85f*hx;
                tilt.c.half_wb = .31f*(z1-z0);
                tilt.handoff = {};
                tilt.s = {};
                tilt.s.pitch = s.pitch;
                tilt.s.roll = s.roll;
                tilt.s.lying = tilt.told = true;
                tilt.sent = -2.f;
            }
            entry->applied = c.car;
        }
    });
    // ---- where they are
    const bool dark = cars_need_lights();
    dt = std::max(dt, 1e-4f);
    for (NpcCar& c : npc_cars_) {
        if (c.agent < 0) continue;
        const npc::View& v = views[size_t(c.agent)];
        JeepState& J = *c.car;
        // A live chassis already includes the bent mount in its wheel pose.
        // Keep that offset when traffic starts posing the wheels again.
        const auto* damage=cdmg_ ? cdmg_->car(J,false):nullptr;
        auto traffic_wheel=[&](const glm::mat4& body,int w,float steer,float travel,float roll) {
            auto m=jeep_wheel_from(J,body,w,steer,travel,roll);
            if (damage) m[3]+=body*glm::vec4(damage->st.wheel_shift(w,J.wheel_pos[w],J.wheel_radius),0);
            J.st.rolling_scale[w]=0;
            return m;
        };
        if (J.shuttle_slot >= 0) {
            const size_t slot = size_t(J.shuttle_slot);
            if (!J.shuttle_hit && slot < bus_inst_.size() && !bus_inst_[slot].empty()) {
                // Same four-wheel road fit as the visible bus, without another terrain query.
                // Keep its animated doors, lights and audio until actual contact.
                const glm::mat4& B = bus_inst_[slot].front().xf;
                J.body_prev = J.posed ? J.st.body : B;
                J.st.body = B;
                J.st.velocity = -glm::vec3(B[2]) * v.speed;
                J.st.angular_velocity = glm::vec3(0);
                c.roll = std::remainder(c.roll - v.speed * dt / J.wheel_radius, 6.2831853f);
                for (int w=0; w<4; ++w) J.st.wheel[w] = traffic_wheel(B,w,0,0,c.roll);
                J.lights_on = J.snd_running = false;
                J.posed = true;
                c.last = v.pos; c.last_yaw = v.yaw; c.last_speed = v.speed;
                continue;
            }
            if (slot < bus_shown_.size()) bus_shown_[slot] = 0;
        }
        // (a standing model kept for the body in it - above - goes with its car if that drives off after all)
        if (c.still && !(v.style & npc::kCarCarried) && !(std::abs(v.speed) > 0.05f && holds_body(size_t(&c - npc_cars_.data())))) {          // (a car that stands: laid on its wheels once, when it is lent - then left alone)
            // (on its four wheels - car_on_ground - within 320 m of the eye; beyond, at its view's height, and laid again
            //  on its wheels once the eye comes within 320 m: c.roll 1 says it was laid the simple way)
            const bool near_eye = glm::distance(v.pos, eye) < 320.0f;
            // (2026-12-11: and laid again wherever the car has gone since - struck, it slides with its driver's speed 0, still
            //  "standing": its model and its body for the physics stayed where it had been laid, the car itself slid on
            //  unseen, and when the model was lent again it was suddenly somewhere else. npc/car_slide.h still_moved)
            const bool slid = J.posed && npc::car_slide::still_moved(c.last, c.last_yaw, v.pos, v.yaw);
            if (!J.posed || (near_eye && c.roll > 0.5f) || slid) {
                const glm::mat4 G = near_eye ? car_on_ground(J, v.pos, -v.yaw) : glm::translate(glm::mat4(1.0f), v.pos) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
                const PhysicsWorld::VehicleState was = J.st;
                c.roll = near_eye ? 0.0f : 1.0f;
                J.st.body = (cars_x_ && !cars_x_->tilt.empty()) ? G * crash_tilt_m(cars_x_->tilt, &J) : G; J.st.steer = 0.0f;
                for (int w = 0; w < 4; ++w) J.st.wheel[w] = traffic_wheel(G, w, 0.0f, 0.0f, 0.0f);
                J.lights_on = false; J.snd_running = false; J.brake_in = 0.0f; J.door_want[0] = J.door_want[1] = 0.0f;
                J.body_prev = slid ? was.body : G; J.posed = true;
                jeep_place(J, slid ? was : J.st, dt);
                c.last = v.pos; c.last_yaw = v.yaw; c.last_speed = 0.0f;
            }
            continue;
        }
        // What the body does on its springs, from how the car moves: it lies on the slope it
        // climbs, leans out of a bend with the sideways pull, squats under power and dips its
        // nose under the brakes. The front wheels point where the turn says they must.
        const glm::vec3 d = v.pos - c.last;
        const float dh = glm::length(glm::vec2(d.x, d.z));
        const float dir = v.speed < 0.0f ? -1.0f : 1.0f;
        if (dh > 0.02f && dh < 5.0f) c.pitch += (std::atan2(d.y * dir, dh) - c.pitch) * std::min(1.0f, dt * 5.0f);
        float turn = v.yaw - c.last_yaw;
        while (turn > 3.14159265f) turn -= 6.2831853f;
        while (turn < -3.14159265f) turn += 6.2831853f;
        const float yaw_rate = turn / dt;
        const float wheelbase = std::abs(J.wheel_pos[2].z - J.wheel_pos[0].z);
        const float steer = std::abs(v.speed) > 0.3f ? glm::clamp(-std::atan(yaw_rate * wheelbase / v.speed), -0.6f, 0.6f) : c.steer;
        c.steer += (steer - c.steer) * std::min(1.0f, dt * 8.0f);
        c.roll = std::remainder(c.roll - v.speed / std::max(J.wheel_radius, 0.1f) * dt, 6.2831853f);
        const bool jump = !J.posed;
        const float accel = jump ? 0.0f : glm::clamp((v.speed - c.last_speed) / dt, -8.0f, 8.0f) * dir;
        const float lean_want = glm::clamp(v.speed * yaw_rate * 0.011f, -0.07f, 0.07f);
        const float dip_want = glm::clamp(accel * 0.009f, -0.035f, 0.03f);
        // THE BODY ON ITS SPRINGS (2026-12-04, npc/car_body.h - the why): it leans and nods as a mass on this kind's
        // springs - how far by its centre of mass, track, wheelbase and springs (npc/car_handling.h, the rows the
        // simulated car of the kind is built from), swinging at its own frequency: a tipper leans four times what a
        // saloon does, slowly, and nods back when it has stopped; a full one more. VIBE_OLD_NPC_LEAN=1: as before
        // (0.011 rad per m/s2 for every kind, eased). VIBE_LOG_NPC_BODY=1: the nearest cars' lean and dive once a second.
        static const bool old_lean = std::getenv("VIBE_OLD_NPC_LEAN") != nullptr;
        if (old_lean) {
            c.lean += (lean_want - c.lean) * std::min(1.0f, dt * 3.5f);
            c.dip += (dip_want - c.dip) * std::min(1.0f, dt * 3.0f);
        } else {
            if (jump) J.sway = npc::BodySway();
            const size_t cut = J.dir.find_last_of("/\\");
            const npc::CarHandling* hd = npc::car_handling(J.dir.c_str() + (cut == std::string::npos ? 0 : cut + 1));
            const float track = std::max(std::abs(J.wheel_pos[1].x - J.wheel_pos[0].x), 1.0f);
            const float h_load = J.load * 0.30f;       // (a tipper's load sits high)
            const npc::BodyTune bt = hd ? npc::body_tune(hd->spring_hz, hd->damping, hd->com_height + h_load, hd->antiroll, J.tune.mass * (1.0f + 0.6f * J.load), track, std::max(wheelbase, 1.5f), J.wheel_radius)
                                        : npc::BodyTune();
            npc::body_sway_step(J.sway, -glm::clamp(v.speed * yaw_rate, -9.0f, 9.0f), accel, bt, dt);
            c.lean = J.sway.roll; c.dip = -J.sway.pitch;
            if (static const bool lgb = std::getenv("VIBE_LOG_NPC_BODY") != nullptr; lgb && frame_number_ % 60 == 0 && glm::distance(v.pos, player_.eye_position()) < 60.0f)
                log::infof("[npc-body] car %d (%s) %.1f m/s: sideways %.2f m/s2, along %.2f m/s2 -> lean %.2f deg (steady %.2f per m/s2, %.2f Hz), dive %.2f deg (%.2f per m/s2, %.2f Hz)", c.agent, J.dir.c_str(), double(v.speed),
                           double(v.speed * yaw_rate), double(accel), double(glm::degrees(J.sway.roll)), double(glm::degrees(bt.roll_per_a)), double(bt.roll_hz), double(glm::degrees(J.sway.pitch)), double(glm::degrees(bt.pitch_per_a)), double(bt.pitch_hz));
        }
        if (jump) { c.lean = 0.0f; c.dip = 0.0f; }
        const PhysicsWorld::VehicleState prev = J.st;
        // (the wheels stand on the road; the body turns about a line a little above the axles)
        // ON ITS FOUR WHEELS (2026-11-27, "NPC cars a bit inside the road or floating"): the NPC
        // engine's height is its lane's centre line - points 20 m apart, eased toward a point ahead,
        // and nothing of a bridge's deck, a paved place, the road's crown where it overtakes, a region's
        // ground; nor is it moved when the car is struck or stands with its driver shot. So within
        // kFitReach of the eye the body is laid on the ground under its four wheels (car_on_ground:
        // the same ground the simulated car stands on), height, pitch and roll; beyond, the lane's
        // height and the pitch of its way are good enough. VIBE_NPC_CAR_LANE_Y=1: as before everywhere.
        static const bool kLaneY = std::getenv("VIBE_NPC_CAR_LANE_Y") != nullptr;
        constexpr float kFitReach = 320.0f;
        glm::mat4 G;
        float ride_susp[2] = { 0.0f, 0.0f };      // (THE RIDE: the wheels' travel, front and rear)
        if (v.style & npc::kCarCarried) {
            // (2026-12-05: ON A RECOVERY TRUCK - npc/works.h Tow: where the truck's winch or bed holds it, nose up by aim.x)
            G = glm::translate(glm::mat4(1.0f), v.pos) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), v.aim.x, glm::vec3(1.0f, 0.0f, 0.0f));
            c.lean = 0.0f; c.dip = 0.0f; c.steer = 0.0f;
        } else if (!kLaneY && glm::distance(v.pos, eye) < kFitReach) {
            static double fit_us = 0.0; static int fit_n = 0;
            const auto t0 = std::chrono::steady_clock::now();
            // THE RIDE (2026-12-03, npc/car_ride.h; "its now sticky to the road ... it should take off a bit"): the
            // body is not laid on the ground under its wheels - each axle is a mass on a spring over it. Slowly that
            // is the same thing; over a crater's rim at speed the body is thrown up, the wheels hang, and it comes
            // down on to its springs further on. Height and pitch from the two axles; the roll stays the ground's.
            // VIBE_NPC_NO_RIDE=1: laid on the ground as before. Every flight of 0.12 s or more is logged ("[ride]").
            static const bool kNoRide = std::getenv("VIBE_NPC_NO_RIDE") != nullptr;
            vibe::fn_part([&] {      // (its `return`s are the lambda ground_for's)
            if (kNoRide) {
                G = car_on_ground(J, v.pos, -v.yaw);
            } else {
                if (g_npc_ride.size() != npc_cars_.size()) g_npc_ride.assign(npc_cars_.size(), NpcRide{});
                NpcRide& Rd = g_npc_ride[size_t(&c - npc_cars_.data())];
                const glm::mat4 Ry = glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
                // WHICH GROUND (2026-12-03): car_ground knows no height - under a bridge it answers the deck, on a flyover
                // the land beneath. A car that passed such a place had its ground leap by the bridge's height and fall
                // away again: "[ride] ... left the ground ... 5.73 m high", and where it came down the guard held it,
                // sideways across the lane (the pickup in the night picture). The car's own height (the lane's: right
                // to a metre) says which level it is on: where car_ground is more than 2.5 m from it, the deck of the
                // line it is on if that fits, else its lane's own height.
                // THE LOW END OF A FLYOVER (2026-12-04, the owner: "cars stuck inside the exit ramp at the big interchange"):
                // "more than 2.5 m from it" left out the last 30 - 40 m of every flyover, where its deck is LESS than
                // 2.5 m over the land beneath: there car_ground (the land) was taken, and the car was drawn under the
                // deck, up to 2.5 m deep in the ramp - a queue stands just there, at the foot of the commuters' ramp.
                // Where the deck came within reach it leapt up ("[ride] ... left the ground 1.3 s, 1.5 m high"). So:
                // of the land and the deck of the line it is on, the one NEARER the car's own height.
                // VIBE_OLD_LEVEL=1: as before. VIBE_LOG_STUCK=1 says each car the old rule would have put under a deck.
                static const bool kOldLevel = std::getenv("VIBE_OLD_LEVEL") != nullptr, kLogLevel = std::getenv("VIBE_LOG_STUCK") != nullptr;
                auto ground_for = [&](float x, float z) {
                    const float g = car_ground(x, z);
                    float dk = 0.0f;
                    const int li = highway::on_line(x, z, v.pos.y);
                    const bool deck = li >= 0 && highway::deck_of(li, x, z, dk) && std::abs(dk - v.pos.y) <= 2.5f;
                    if (kLogLevel && deck && std::abs(g - v.pos.y) <= 2.5f && dk - g > 0.3f && std::abs(dk - v.pos.y) < std::abs(g - v.pos.y)) {
                        static std::vector<uint64_t> said; if (said.size() < views.size()) said.assign(views.size(), 0);
                        if (size_t(c.agent) < said.size() && frame_number_ - said[size_t(c.agent)] > 120) {
                            said[size_t(c.agent)] = frame_number_;
                            log::infof("[level] car %d at (%.1f, %.1f) %.1f m/s on line %d: its lane at %.2f, the deck at %.2f, the land beneath at %.2f - %s", c.agent, double(v.pos.x), double(v.pos.z), double(v.speed), li, double(v.pos.y), double(dk), double(g), kOldLevel ? "DRAWN ON THE LAND, inside the ramp" : "drawn on the deck (the old rule: on the land, inside the ramp)");
                        }
                    }
                    if (!kOldLevel) return npc::car_level(v.pos.y, g, deck, dk);      // (npc/car_level.h)
                    if (std::abs(g - v.pos.y) <= 2.5f) return g;
                    if (deck) return dk;
                    return v.pos.y;
                };
                float h[4];
                const bool tele = jump || Rd.agent != c.agent || dh > 5.0f || Rd.frame + 1 != frame_number_;
                Rd.road.heights(h,v.pos.x,v.pos.z,v.yaw,v.pos.y,glm::distance(v.pos,eye),
                                dt*sim_rate,tele || Rd.f.air || Rd.r.air,[&](int w) {
                    const glm::vec3 p = glm::vec3(Ry * glm::vec4(J.wheel_pos[w].x, 0.0f, J.wheel_pos[w].z, 0.0f));
                    return ground_for(v.pos.x + p.x, v.pos.z + p.z);
                });
                Rd.frame = frame_number_;
                Rd.agent = c.agent; Rd.cool = std::max(0.0f, Rd.cool - dt);
                npc::RideTune rt; rt.throw_max = std::min(6.0f, 0.35f * std::abs(v.speed));      // (a rim at 20 m/s throws it; a kerb at a walk does not)
                // The change in road height happened over the simulation step.
                // Dividing it by render time launches a truck on an ordinary
                // uphill approach when the traffic clock is accelerated.
                const float ride_dt = dt * sim_rate;
                ride_susp[0] = -npc::ride_step(Rd.f, 0.5f * (h[0] + h[1]), ride_dt, rt, tele);
                ride_susp[1] = -npc::ride_step(Rd.r, 0.5f * (h[2] + h[3]), ride_dt, rt, tele);
                const float zf = 0.5f * (J.wheel_pos[0].z + J.wheel_pos[1].z), zr = 0.5f * (J.wheel_pos[2].z + J.wheel_pos[3].z);
                const float xl = 0.5f * (J.wheel_pos[0].x + J.wheel_pos[2].x), xr = 0.5f * (J.wheel_pos[1].x + J.wheel_pos[3].x);
                const float hl = 0.5f * (h[0] + h[2]), hri = 0.5f * (h[1] + h[3]);
                const float base = std::max(std::abs(zr - zf), 0.5f), track = std::max(std::abs(xr - xl), 0.5f);
                const float pitch = std::atan2(Rd.f.y - Rd.r.y, base), rollg = std::atan2(hri - hl, track);
                const float y = Rd.r.y + (Rd.f.y - Rd.r.y) * (0.0f - zr) / (zf - zr != 0.0f ? zf - zr : 1.0f) + (hri - hl) * (0.0f - 0.5f * (xl + xr)) / track;
                G = glm::translate(glm::mat4(1.0f), glm::vec3(v.pos.x, y, v.pos.z)) * Ry *
                    glm::rotate(glm::mat4(1.0f), pitch, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), rollg, glm::vec3(0.0f, 0.0f, 1.0f));
                for (int ax = 0; ax < 2; ++ax) {
                    const npc::AxleRide& A = ax == 0 ? Rd.f : Rd.r;
                    if (!A.landed || A.flew_t < 0.12f) continue;
                    log::infof("[ride] car %d at (%.0f, %.0f) doing %.1f m/s: its %s wheels left the ground for %.2f s, %.2f m high, and came down at %.1f m/s",
                               c.agent, double(v.pos.x), double(v.pos.z), double(std::abs(v.speed)), ax == 0 ? "front" : "rear", double(A.flew_t), double(A.flew_h), double(A.land_v));
                    // (a hard landing: dust from under the wheels; and its driver is shaken - it loses speed, he stands a moment)
                    if (A.land_v > 2.5f && gpup::on()) {
                        const glm::vec3 fw(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
                        gpup::Burst d; d.kind = gpup::Dust; d.count = uint32_t(std::min(6.0f + 2.0f * A.land_v, 30.0f));
                        d.pos = glm::vec3(v.pos.x, y + 0.2f, v.pos.z) + fw * (ax == 0 ? 1.3f : -1.3f); d.pos_jit = glm::vec3(0.9f, 0.1f, 0.9f);
                        d.vel = fw * (0.3f * std::abs(v.speed)) + glm::vec3(0.0f, 0.8f, 0.0f); d.vel_jit = 1.0f + 0.3f * A.land_v;
                        d.size = 0.35f; d.size_jit = 0.4f; d.life = 2.2f; d.color = glm::vec3(0.46f, 0.40f, 0.32f); d.opacity = 0.30f; d.floor_y = y - 0.3f;
                        gpup::emit(d);
                    }
                    if (A.land_v > 5.0f && Rd.cool <= 0.0f && npc_ && !npc_->replica()) {
                        const glm::vec3 fw(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
                        npc_->push_car(c.agent, -fw * std::min(0.45f * std::abs(v.speed), 8.0f), 0.0f);
                        Rd.cool = 2.0f;
                    }
                }
            }
            });
            fit_us += double(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count()) * 1e-3; ++fit_n;
            if (static const bool lg = std::getenv("VIBE_LOG_NPC_GROUND") != nullptr; lg && frame_number_ % 300 == 0 && fit_n > 0) {
                log::infof("[npc-cars] on the ground: %d cars laid in 300 frames, %.1f us each, %.3f ms a frame; car %d at (%.1f, %.2f, %.1f): the lane said y %.2f, the wheels' ground %.2f",
                           fit_n, fit_us / fit_n, fit_us / 300.0 * 1e-3, c.agent, double(v.pos.x), double(G[3].y), double(v.pos.z), double(v.pos.y), double(G[3].y));
                fit_us = 0.0; fit_n = 0;
            }
        } else {
            G = glm::translate(glm::mat4(1.0f), v.pos) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f)) *
                glm::rotate(glm::mat4(1.0f), c.pitch, glm::vec3(1.0f, 0.0f, 0.0f));
        }
        if (cars_x_ && !cars_x_->tilt.empty()) {
            // (crashes round 5: while the driven car's cage pushes it, it is drawn WHERE THE CAGE HAS IT - its view (a commuter's carried on by
            //  its pace, npc/car_show.h) ran 0.5 m on into the striker in 0.2 s; and struck, it is pitched, rolled, on its side)
            if (const auto ti = cars_x_->tilt.find(&J); ti != cars_x_->tilt.end() && ti->second.fed + 1 >= frame_number_) G = ti->second.plate;
            G = G * crash_tilt_m(cars_x_->tilt, &J);
        }
        {   // (its snow: blown off as it drives, settling again where it stands in falling snow - cars_snow_tick)
            VIBE_CAR_WEATHER_IN(cw_in)
            car_weather_tick(J, std::abs(v.speed), dt, physics_.get(), cw_in, env_->ws_rate);      // (and its wetness: engine/weather_surface.h)
        }
        const glm::vec3 pivot(0.0f, J.wheel_radius + 0.15f, 0.0f);
        const glm::mat4 B = G * glm::translate(glm::mat4(1.0f), pivot) * glm::rotate(glm::mat4(1.0f), c.lean, glm::vec3(0.0f, 0.0f, 1.0f)) *
                            glm::rotate(glm::mat4(1.0f), c.dip, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::translate(glm::mat4(1.0f), -pivot);
        J.st.body = B;
        J.st.steer = c.steer;
        for (int w = 0; w < 4; ++w) J.st.wheel[w] = traffic_wheel(G, w, c.steer, ride_susp[w < 2 ? 0 : 1], c.roll);      // (the wheels at the end of their travel when the body is thrown up: THE RIDE)
        J.lights_on = dark && v.pose == npc::Pose::Drive;
        J.snd_running = J.shuttle_slot < 0 && v.pose == npc::Pose::Drive; // bus_place already voices the shuttle
        // (its doors: open while somebody of its people gets in or out by them - shut again for the last half second)
        J.door_want[0] = J.door_want[1] = 0.0f;
        for (const npc::View& p : views) {
            if (p.kind != npc::Kind::Person || int(p.car) != c.agent || (p.act != npc::Act::CarEnter && p.act != npc::Act::CarExit)) continue;
            if (p.act_t > 0.05f && p.act_t < npc::kActTime[int(p.act)] - 0.55f) J.door_want[p.seat & 1] = 1.0f;
        }
        // (2026-12-03: and while it stands with its driver at the wheel - a queue is a row of brake lights)
        // THE BRAKE LAMP (2026-12-04; engine/car_lamps.h BrakeLamp - the why): from the smoothed deceleration, with
        // two thresholds and a least time on; held at a stand. VIBE_OLD_BRAKE_LAMP=1: the frame's own difference, as
        // before. VIBE_LOG_BRAKE=1: every 10 s how often the lamps of the shown cars came on by each rule.
        vibe::fn_part([&] {
        {
            const bool was = J.brake_lamp.on;
            const bool raw = (accel < -0.8f && std::abs(v.speed) > 0.2f) || (v.pose == npc::Pose::Drive && std::abs(v.speed) < 0.15f);
            if (jump) J.brake_lamp = car_lamps::BrakeLamp();
            const bool lit = car_lamps::brake_lamp_step(J.brake_lamp, accel, std::abs(v.speed), v.pose == npc::Pose::Drive, dt);
            static const bool old_rule = std::getenv("VIBE_OLD_BRAKE_LAMP") != nullptr;
            J.brake_in = (old_rule ? raw : lit) ? 1.0f : 0.0f;
            if (static const bool lb = std::getenv("VIBE_LOG_BRAKE") != nullptr; lb) {
                static int ons_raw = 0, ons_new = 0, short_raw = 0, cars = 0; static float t_acc = 0.0f;
                static std::vector<std::pair<const JeepState*, std::pair<bool, float>>> rawst;      // (per car: the old rule's lamp and how long it has been on)
                auto it = std::find_if(rawst.begin(), rawst.end(), [&](const auto& e) { return e.first == &J; });
                if (it == rawst.end()) { rawst.push_back({ &J, { false, 0.0f } }); it = rawst.end() - 1; }
                if (raw && !it->second.first) { ++ons_raw; it->second.second = 0.0f; }
                if (!raw && it->second.first && it->second.second < 0.3f) ++short_raw;      // (a wink: on for under 0.3 s)
                it->second.first = raw; it->second.second += dt;
                if (lit && !was) ++ons_new;
                if (&c == &npc_cars_.front()) {
                    t_acc += dt;
                    cars = 0; for (const NpcCar& o : npc_cars_) if (o.agent >= 0 && o.car->posed) ++cars;
                    if (t_acc >= 10.0f) {
                        log::infof("[brake] 10 s, %d cars shown: the old rule lit a lamp %d times (%d of them winks under 0.3 s), the new rule %d times", cars, ons_raw, short_raw, ons_new);
                        t_acc = 0.0f; ons_raw = ons_new = short_raw = 0;
                    }
                }
            }
        }
        });
        J.body_prev = jump ? B : prev.body;
        J.posed = true;
        jeep_place(J, jump ? J.st : prev, dt);
        c.last = v.pos; c.last_yaw = v.yaw; c.last_speed = v.speed;
    }
}

// A seat of the car lent to an NPC car (0 the driver's, 1 beside): where the hips are and the
// hands go - on the wheel, or on the knees. False when that car is not shown.
bool VulkanEngine::npc_car_seat(int agent, int seat, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::CharacterAnimationInput::SeatExtras* more) const {
    if (agent>=race_seat::fleet_base) {
        const size_t slot=size_t(agent-race_seat::fleet_base);
        if (seat!=0 || slot>=jeep_all_.size() || !jeep_all_[slot] || !jeep_all_[slot]->posed) return false;
        jeep_seat(*jeep_all_[slot],hip,hand_l,hand_r,legs,more);
        return true;
    }
    for (const NpcCar& c : npc_cars_) {
        if (c.agent != agent || !c.car->posed) continue;
        const JeepState& J = *c.car;
        if (seat == 0) { jeep_seat(J, hip, hand_l, hand_r, legs, more); return true; }
        if (seat != 1) return false;
        const glm::vec3 s(-J.hip.x, J.hip.y, J.hip.z);
        hip = J.st.body * glm::translate(glm::mat4(1.0f), s);
        hand_l = glm::vec3(J.st.body * glm::vec4(s + glm::vec3(-0.17f, 0.14f, -0.36f), 1.0f));
        hand_r = glm::vec3(J.st.body * glm::vec4(s + glm::vec3( 0.17f, 0.14f, -0.36f), 1.0f));
        legs = J.legs;
        if (more) jeep_seat_feet(J, true, *more);
        return true;
    }
    return false;
}

// Where the cars stand (their bodies' origins): the trail in the grass is pressed under them
// (grass_trail.cpp).
void VulkanEngine::jeep_positions(std::vector<glm::vec3>& out) const {
    out.clear();
    for (const JeepState* c : jeep_all_)
        if (c->posed) out.push_back(glm::vec3(c->st.body[3]));
}

// =======================================================================================
// CARS STRIKE CARS. One car is simulated on this machine (jeep_); every other car - the
// players' cars that stand, the ones other players drive, the NPC engine's traffic - is a
// place somebody else decides. So that they are solid to each other:
//   * every other car near the simulated one is given to the physics as a body that is moved,
//     not simulated (PhysicsWorld::vehicle_set_cars): the simulated car runs into it, is
//     struck by it and bounces off it as off anything else. In multiplayer every machine does
//     this for its own car against where the others are said to be - two drivers who meet
//     each bounce off the other on their own machine;
//   * a car that is struck must move too, and whoever owns it moves it. A players' car that
//     nobody simulates (it stands where it was left) is this machine's when this machine left
//     it there, or nobody's - then the machine whose car struck it takes it over (it tells the
//     others of it from then on: jeep_net_send). It slides and turns on the ground, less and
//     less, and stops at a wall. An NPC car is the NPC engine's: the blow is handed to it
//     (npc::World::push_car) - by the host directly, by a client as Event::NpcCarPush;
//   * the blow itself: outlines on the ground plan (the car's box between its wheels), the
//     gap between two of them and the speed they close at. What is struck goes off with the
//     striker's share of that speed by weight - what a blow without bounce gives.
// And the NPC engine's traffic is told where the players' cars are (npc_feed_obstacles): it
// keeps behind them, stops for them, and goes round one left on the road when it can.
// Hooks: VIBE_LOG_CARS=1 (every blow), VIBE_NO_CAR_COLLIDE=1 (as before: nothing is solid),
// VIBE_TEST_CAR_CRASH=<frame>[,<metres>] (at that frame another car is stood in the simulated
// car's way), VIBE_NPC_NO_OBSTACLES=1 (the traffic does not see the players' cars).
// (crashes round 5) a struck car's tilt as a matrix in its own frame: pitched about the axle line and rolled about the wheel line it leans to
// (CarTilt, state/car_traffic.h). Identity for a car with none.
// (ROUND 7: A STRUCK CAR'S OWN BEAM CAGE stands on this - the ground only, from the height function cars_collide gives it: no
//  car, nothing else; its only blow is the contact's, handed over from the driven car's cage - struck_cage below)
struct StruckGround : cage_car::World {
    std::function<float(float, float)> h;
    void collide(const cage_car::Car& c, std::vector<cage_car::Contact>& out) override {
        for (const glm::vec3& p : c.contact_points_world()) {
            const float g = h(p.x, p.z);
            if (p.y > g + 0.03f) continue;
            cage_car::Contact k; k.p = p; k.q = glm::vec3(p.x, g, p.z); k.n = glm::vec3(0.0f, 1.0f, 0.0f); k.friction = 0.6f; k.ground = true; k.depth = g - p.y;
            out.push_back(k);
        }
    }
    bool ray(glm::vec3 f, glm::vec3 d, float len, float& t, glm::vec3& n) override {
        if (d.y > -1e-4f) return false;
        const float tt = (f.y - h(f.x, f.z)) / -d.y;
        if (tt < 0.0f || tt > len) return false;
        t = tt; n = glm::vec3(0.0f, 1.0f, 0.0f); return true;
    }
};
static constexpr int kMaxStruckCages = 4;      // (round 7: at most this many struck cars fold by their own beams at once - the rest by the top-up blow)

static glm::mat4 crash_tilt_m(const std::unordered_map<const void*, CarTilt>& m, const void* car) {
    const auto it = m.find(car);
    if (it == m.end()) return glm::mat4(1.0f);
    const car_tilt::State& s = it->second.s; const car_tilt::Car& c = it->second.c;
    const glm::vec3 pivot(s.roll > 0.0f ? -c.half_track : c.half_track, 0.0f, it->second.zmid + (s.pitch > 0.0f ? c.half_wb : -c.half_wb));
    const auto tilt=glm::translate(glm::mat4(1.0f), pivot) * glm::rotate(glm::mat4(1.0f), s.pitch, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), s.roll, glm::vec3(0.0f, 0.0f, 1.0f)) * glm::translate(glm::mat4(1.0f), -pivot);
    return it->second.handoff.draw(tilt);
}

void VulkanEngine::cars_collide(float dt) {
    if (!jeep_ || !physics_ || !cars_x_ || dt <= 0.0f) return;
    CarTrafficState& X = *cars_x_;
    static const bool off = std::getenv("VIBE_NO_CAR_COLLIDE") != nullptr;
    static const bool lg = std::getenv("VIBE_LOG_CARS") != nullptr;
    static const bool crash_log = std::getenv("VIBE_TEST_CRASH") != nullptr;      // (the staged crashes say what happened)
    JeepState& me = *jeep_;
    const bool home = globe::current().home;
    bool sim = me.spawned && me.posed && home;
    for (auto& kv : X.shove) { kv.second.cool = std::max(0.0f, kv.second.cool - dt); kv.second.claim = std::max(0.0f, kv.second.claim - dt); }
    for (float& t : X.npc_cool) t = std::max(0.0f, t - dt);
    if (off || !home) { if (me.spawned) physics_->vehicle_set_cars(nullptr, 0, dt); return; }
    const float wl = rt_.water_level;
    // (what a car stands on: the ground, or a bridge's deck over it)
    auto surface = [wl](float x, float z) {
        float h = world_ground_height(x, z, wl, 9), dh = 0.0f;
        if (highway::deck(x, z, dh)) h = std::max(h, dh);
        return h;
    };
    // body_box estimates the smoke exclusion zone from the wheels.
    // Use the rest cage for longitudinal sweeps and staged bumper gaps.
    auto cage_span=[](const JeepState& car,float& nose,float& tail) {
        if (car.tune.cage_nodes.empty()) return;
        nose=tail=car.tune.cage_nodes.front().z;
        for (const auto& p:car.tune.cage_nodes) {
            nose=std::min(nose,p.z);
            tail=std::max(tail,p.z);
        }
    };
    // VIBE_TEST_CAR_SLAM=<frame>[,<m/s>[,<way>[,<offset m>]]]: at that frame another car is stood next to the simulated one
    // and the simulated one is thrown into it at that speed (tests: a hit and its dents). <way> 0: the other
    // beside it on its left, thrown sideways (a T-bone into its door); 1: behind it, thrown backwards (its
    // rear); 2: ahead of it, thrown forwards (its front); 3 (round 6): ahead of it ACROSS, thrown forwards into its door; 4: ahead of it FACING it, thrown forwards - a head-on. VIBE_TEST_CAR_DROP=<frame>[,<m>]: the simulated car
    // turned upside down that high over where it stands and let fall on its roof.
    if (static const char* ts = std::getenv("VIBE_TEST_CAR_SLAM"); ts && sim) {
        int at = 0, way = 0; float sp = 12.0f, off = 0.0f;
        std::sscanf(ts, "%d,%f,%d,%f", &at, &sp, &way, &off);      // (round 5: a fourth number - the other stood that far to the simulated car's right: an offset hit)
        if (static bool stood = false; !stood && int(frame_number_) >= at && jeep_all_.size() > 1) {       // (the first step from that frame on: not every frame has a step)
            stood = true;
            JeepState* t = jeep_all_[jeep_all_[0] == jeep_ ? 1 : 0];
            const glm::vec3 r = glm::normalize(glm::vec3(me.st.body[0].x, 0.0f, me.st.body[0].z));
            const glm::vec3 f = glm::normalize(-glm::vec3(me.st.body[2].x, 0.0f, me.st.body[2].z));
            const float yaw_me = std::atan2(-f.x, -f.z);
            const float half_len = 0.5f * std::abs(me.wheel_pos[2].z - me.wheel_pos[0].z) + 1.0f;
            const glm::vec3 to = way == 1 ? -f : (way >= 2) ? f : -r;        // (where the other stands, and the way thrown)
            const float gap = way == 0 ? 4.0f : way == 3 ? half_len + 1.5f : 4.3f + half_len;      // (the other end on: its nose 0.5 m or so off; round 6, way 3: across ahead - its door 0.5 m off the nose)
            glm::vec3 p = glm::vec3(me.st.body[3]) + to * gap;
            if (way != 0) p += r * off;
            p.y = surface(p.x, p.z);
            car_settle(*t, p, (way == 0 || way == 3) ? yaw_me + 1.5708f : way == 4 ? yaw_me + 3.14159265f : yaw_me);      // (beside: end on, its nose to the door - a T-bone; ahead / behind: in line)
            // VIBE_TEST_PILEUP=1: stage two more parked cars beyond a
            // way-2 slam. The second and third hits must come from the queue.
            if (const char* queue=std::getenv("VIBE_TEST_PILEUP"); way==2 && queue && queue[0]!='0') {
                auto* previous=t;
                int added=0;
                for (auto* next : jeep_all_) {
                    if (next==jeep_ || next==t || next->driving || next->tune.cage_nodes.empty()) continue;
                    float hx,lo,hi,hx2,lo2,hi2;
                    if (added==1 && queue[0]!='1' && next->dir!=std::string("assets/")+queue) continue;
                    previous->body_box(hx,lo,hi);
                    next->body_box(hx2,lo2,hi2);
                    cage_span(*previous,lo,hi);
                    cage_span(*next,lo2,hi2);
                    p+=f*(hi2-lo+0.35f);
                    p.y=surface(p.x,p.z);
                    car_settle(*next,p,yaw_me);
                    log::infof("[pileup] staged %s ahead of %s",next->dir.c_str(),previous->dir.c_str());
                    previous=next;
                    if (++added==2) break;
                }
            }
            const glm::vec3 com(me.st.body * glm::vec4(0.0f, me.tune.com_height, 0.0f, 1.0f));
            physics_->vehicle_impulse(to * (me.tune.mass * sp), com);
            if (cdmg_) cdmg_->blow_skip = 3;      // (the throw is no blow: no dent, no shake from it)
            log::infof("[cars] test: %s stood %s the simulated car; it is thrown into it at %.0f m/s", t->dir.c_str(), way == 1 ? "behind" : way == 2 ? "ahead of" : "beside", double(sp));
        }
    }
    if (static const char* td = std::getenv("VIBE_TEST_CAR_DROP"); td && sim) {
        int at = 0; float h = 3.0f;
        std::sscanf(td, "%d,%f", &at, &h);
        if (int(frame_number_) == at) {
            const glm::vec3 f = glm::normalize(-glm::vec3(me.st.body[2].x, 0.0f, me.st.body[2].z));
            glm::vec3 p(me.st.body[3]);
            p.y = surface(p.x, p.z) + h + 1.6f;
            physics_->vehicle_teleport(p, std::atan2(-f.x, -f.z), 3.14159265f);
            log::infof("[cars] test: the simulated car upside down %.1f m over the ground, let fall", double(h));
        }
    }
    if (static const char* tc = std::getenv("VIBE_TEST_CAR_CRASH"); tc && sim) {
        int at = 0; float ahead = 45.0f;
        std::sscanf(tc, "%d,%f", &at, &ahead);
        if (static bool stood = false; !stood && int(frame_number_) >= at && jeep_all_.size() > 1) {       // (the first step from that frame on: not every frame has a step)
            stood = true;
            JeepState* t = jeep_all_[jeep_all_[0] == jeep_ ? 1 : 0];
            const glm::vec3 f = -glm::vec3(me.st.body[2]);
            glm::vec3 p = glm::vec3(me.st.body[3]) + glm::normalize(glm::vec3(f.x, 0.0f, f.z)) * ahead;
            p.y = surface(p.x, p.z);
            jeep_park(*t, p, std::atan2(-f.x, -f.z) + 0.6f);
            log::infof("[cars] test: %s stood %.0f m ahead of the simulated car, at (%.1f, %.1f, %.1f)", t->dir.c_str(), double(ahead), p.x, p.y, p.z);
        }
    }

    // VIBE_TEST_CRASH=<frame>,<kind>,<km/h>: a staged crash at that frame; every blow is logged ([cars]).
    //   0  head-on, 1 into its left side (a T-bone): the simulated car is thrown at the nearest car of the traffic
    //      that drives (4 m/s and more, within 400 m), to meet it a second later (a third of a second from the side);
    //   2  a rear-end shunt: another of the players' cars is stood 16 m ahead of the simulated one, in line, and the
    //      simulated one is thrown at it (2026-12-03: thrown after a car of the traffic it never met it - the road
    //      curves, the thrown car coasts; run it with VIBE_NO_NPC=1 on a straight stretch);
    //   3  the traffic rams the player: the simulated car is stood still in the way of the nearest driving car of
    //      the traffic, a second ahead of it, facing the same way (struck from behind);
    //   4  as 3, but across its way (struck in the side);
    //   8  into the side of a real route bus, 9 head-on. Include buses stopped for passengers.
    //   7  (round 7) head-on into a MOVING car that cannot turn away: the simulated car is set down in its lane 0.3 s ahead of it,
    //      facing it, and thrown; the NPC car is made to slide on at its speed from then on (no driver steering it off).
    //   6  a car of the traffic that STANDS (parked, a wreck - its model is laid once: npc_cars_place) struck head-on.
    //      The struck car is logged every 3rd frame for 10 s ("[cars] track"): where it is, its model, the simulated car.
    // With VIBE_NPC_NO_OBSTACLES=1 the traffic does not see it coming. The throw itself is no blow (blow_skip).
    vibe::fn_part([&] {
    if (static const char* tk = std::getenv("VIBE_TEST_CRASH"); tk && sim) {
        static int at = 0, kind = 0; static float kmh = 60.0f; static bool read = false, done = false;
        if (!read) { read = true; std::sscanf(tk, "%d,%d,%f", &at, &kind, &kmh); }
        const float sp = kmh / 3.6f;
        auto thrown = [&](glm::vec3 p, glm::vec3 dir) {
            dir = glm::normalize(glm::vec3(dir.x, (surface(p.x + dir.x * 5.0f, p.z + dir.z * 5.0f) - surface(p.x, p.z)) / 5.0f, dir.z));      // (along the road as it climbs: thrown level at speed, the nose went into the rise)
            physics_->vehicle_impulse(dir * (me.tune.mass * sp), p + glm::vec3(0.0f, me.tune.com_height, 0.0f));
            if (cdmg_) cdmg_->blow_skip = 3;
        };
        vibe::fn_part([&] {
        if (!done && int(frame_number_) >= at && kind == 2 && jeep_all_.size() > 1) {
            done = true;
            JeepState* t = jeep_all_[jeep_all_[0] == jeep_ ? 1 : 0];
            const glm::vec3 f = glm::normalize(-glm::vec3(me.st.body[2].x, 0.0f, me.st.body[2].z));
            glm::vec3 p = glm::vec3(me.st.body[3]) + f * 16.0f;
            p.y = surface(p.x, p.z);
            car_settle(*t, p, std::atan2(-f.x, -f.z));
            thrown(glm::vec3(me.st.body[3]), f);
            log::infof("[cars] test: frame %d, %s (%.0f kg) stood 16 m ahead of the simulated car (%s, %.0f kg), which is thrown at it at %.0f km/h: from behind", int(frame_number_), t->dir.c_str(), double(t->tune.mass), me.dir.c_str(), double(me.tune.mass), double(kmh));
        } else if (!done && int(frame_number_) >= at && kind != 2) {
            const bool shuttle = kind == 8 || kind == 9;
            const NpcCar* best = nullptr; float bd = shuttle ? 700.0f : 400.0f;
            const glm::vec3 mp(me.st.body[3]);
            for (const NpcCar& nc : npc_cars_) {
                if (nc.agent < 0 || !nc.car->posed || size_t(nc.agent) >= npc_views_.size()) continue;
                const npc::View& v = npc_views_[size_t(nc.agent)];
                if (shuttle != bool(v.style & npc::kCarBus)) continue;
                if (!shuttle && (kind == 6 ? !(v.pose == npc::Pose::Park && std::abs(v.speed) < 0.05f) : v.speed < (kind == 7 ? 8.0f : 4.0f))) continue;
                if (kind == 7 && std::abs(v.pos.y - world_ground_height(v.pos.x, v.pos.z, wl, 9)) > 1.0f) continue;      // (round 7: on the ground, not on a bridge - the first try put the jeep on the road under the car)
                if (const float d = glm::distance(v.pos, mp); d < bd) { bd = d; best = &nc; }
            }
            if (best) {
                done = true;
                const npc::View& v = npc_views_[size_t(best->agent)];
                const glm::vec3 nf(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)), right(-nf.z, 0.0f, nf.x);
                const float T1 = shuttle ? .20f : kind == 1 ? 0.35f : kind == 6 ? 0.4f : kind == 7 ? 0.3f : 1.0f;      // (from the side: a short run - the verge may be a bank or a rail)
                glm::vec3 dir, p;
                X.test_agent = best->agent; X.test_until = frame_number_ + 600;
                if (shuttle) {
                    float hw,z0,z1;
                    best->car->body_box(hw,z0,z1);
                    float carWidth,front,back;
                    me.body_box(carWidth,front,back);
                    dir = kind == 8 ? right : -nf;
                    p = v.pos + nf*(v.speed*T1) - dir*(sp*T1 - front + (kind==8 ? hw : -z0));
                } else if (kind == 0 || kind == 7) {
                    dir = -nf;
                    p = v.pos + nf * ((sp + v.speed) * T1 + 5.0f);
                    if (kind == 7 && npc_ && !npc_->replica()) npc_->push_car(best->agent, nf * 0.05f, 0.0f, true);
                }      // (its driver's speed into a slide: on it goes, straight)
                else if (kind == 6) { dir = -nf; p = v.pos + nf * (sp * T1 + 5.0f); }      // (6: a car that STANDS - parked, a wreck - struck head-on)
                else if (kind == 1) { dir = right; p = v.pos + nf * (v.speed * T1) - right * (sp * T1 + 3.4f); }
                else { dir = kind == 4 ? right : nf; p = v.pos + nf * (v.speed * 1.0f + 5.0f); }
                p.y = surface(p.x, p.z) + 0.30f;       // (set down from a hand above: on a slope the nose must not start in the road)
                physics_->vehicle_teleport(p, std::atan2(-dir.x, -dir.z), 0.0f);
                if (kind <= 1 || kind == 6 || kind == 7 || shuttle) thrown(p, dir);
                else if (cdmg_) cdmg_->blow_skip = 3;
                log::infof("[cars] test: frame %d, the simulated car (%s, %.0f kg) %s NPC car %d (%s, %.0f kg, %.0f km/h, %.0f m off): %s", int(frame_number_), me.dir.c_str(), double(me.tune.mass),
                           kind <= 1 || kind >= 6 ? "thrown at" : "stood in the way of", best->agent, best->car->dir.c_str(), double(best->car->tune.mass), double(v.speed * 3.6f), double(bd),
                           kind == 1 || kind == 8 ? "into its left side" : kind == 0 || kind >= 6 ? "head-on" : kind == 4 ? "across its way" : "facing the same way");
            } else if (shuttle && frame_number_ % 120 == 0) log::infof("[cars] test: no shuttle bus within 700 m yet");
            else if (!shuttle && frame_number_ % 120 == 0) log::infof("[cars] test: no car of the traffic %s within 400 m yet", kind == 6 ? "stands" : "drives");
        }
        });
    }
    });
    // (the struck car for 10 s after a staged crash: where the NPC engine has it, where its model and its body for the physics
    //  are, and the simulated car - every 3rd frame. "suddenly somewhere else": a jump of the car; "ghosting": model or body
    //  away from the car, or the two cars' outlines in each other)
    if (crash_log && X.test_agent >= 0 && frame_number_ <= X.test_until && frame_number_ % 3 == 0 && size_t(X.test_agent) < npc_views_.size()) {
        const npc::View& v = npc_views_[size_t(X.test_agent)];
        const NpcCar* nc = nullptr;
        for (const NpcCar& c : npc_cars_) if (c.agent == X.test_agent) { nc = &c; break; }
        const glm::vec3 m = nc ? glm::vec3(nc->car->st.body[3]) : glm::vec3(0.0f);
        npc::View now_v; const bool has_now = npc_ && npc_->view_now(X.test_agent, now_v);      // (round 3: and where it IS - the agent's own place)
        log::infof("[cars] track %llu: NPC car %d at (%.2f, %.2f) %.1f m/s %s; its model %s(%.2f, %.2f), %.2f m from it; it is at (%.2f, %.2f); the simulated car at (%.2f, %.2f) %.1f m/s, %.2f m from it",
                   (unsigned long long)frame_number_, X.test_agent, double(v.pos.x), double(v.pos.z), double(v.speed), v.pose == npc::Pose::Park ? "parked" : "driving",
                   nc ? "" : "NOT SHOWN ", double(m.x), double(m.z), nc ? double(glm::distance(glm::vec2(m.x, m.z), glm::vec2(v.pos.x, v.pos.z))) : -1.0, has_now ? double(now_v.pos.x) : 0.0, has_now ? double(now_v.pos.z) : 0.0,
                   double(me.st.body[3].x), double(me.st.body[3].z), double(glm::length(me.st.velocity)), double(glm::distance(glm::vec2(me.st.body[3].x, me.st.body[3].z), glm::vec2(v.pos.x, v.pos.z))));
    }

    //   5  two of the traffic: of the two cars of the traffic nearest each other (within 60 m, within reach of
    //      here) one is knocked at the other at that speed (npc::World::push_car - the host's).
    vibe::fn_part([&] {
    if (static const char* t5 = std::getenv("VIBE_TEST_CRASH"); t5 && npc_ && !npc_->replica()) {
        int at5 = 0, kind5 = 0; float kmh5 = 40.0f;
        std::sscanf(t5, "%d,%d,%f", &at5, &kind5, &kmh5);
        if (static bool done5 = false; !done5 && kind5 == 5 && int(frame_number_) >= at5) {
            const glm::vec3 here = (sim && me.driving) ? glm::vec3(me.st.body[3]) : player_.position;
            int a = -1, b = -1; float bd = 60.0f;
            for (const NpcCar& x : npc_cars_) for (const NpcCar& y : npc_cars_) {
                if (&x == &y || x.agent < 0 || y.agent < 0 || !x.car->posed || !y.car->posed) continue;
                if (size_t(x.agent) >= npc_views_.size() || size_t(y.agent) >= npc_views_.size()) continue;
                const glm::vec3 px = npc_views_[size_t(x.agent)].pos, py = npc_views_[size_t(y.agent)].pos;
                // (the one knocked DRIVES, and the other is ahead of it: a parked car is not pushed, and two in neighbouring bays are no crash)
                {
                    const npc::View& vx = npc_views_[size_t(x.agent)];
                    if (vx.speed < 3.0f || x.agent >= npc::kMaxAgents) continue;      // (a commuter's car - a view from kMaxAgents on - is not pushed: npc::World::push_car knows the agents only)
                    const glm::vec3 to = py - px;
                    if (glm::dot(glm::vec2(to.x, to.z), glm::vec2(std::sin(vx.yaw), -std::cos(vx.yaw))) < 0.8f * glm::length(glm::vec2(to.x, to.z))) continue;
                }
                if (std::abs(px.x - here.x) > 240.0f || std::abs(px.z - here.z) > 240.0f || std::abs(px.y - py.y) > 2.0f) continue;
                if (const float d = glm::distance(px, py); d < bd && d > 3.0f) { bd = d; a = x.agent; b = y.agent; }
            }
            if (a >= 0) {
                done5 = true;
                const glm::vec3 pa = npc_views_[size_t(a)].pos, pb = npc_views_[size_t(b)].pos;
                const glm::vec3 d = glm::normalize(glm::vec3(pb.x - pa.x, 0.0f, pb.z - pa.z));
                // (to ARRIVE at that speed: a knocked car slows at 5 m/s2 - npc.cpp -, and the other drives on meanwhile)
                const npc::View& vb = npc_views_[size_t(b)];
                const float v0 = std::sqrt((kmh5 / 3.6f) * (kmh5 / 3.6f) + 10.0f * bd);
                const bool took = npc_->push_car(a, d * v0 + glm::vec3(std::sin(vb.yaw), 0.0f, -std::cos(vb.yaw)) * vb.speed, 0.0f);
                log::infof("[cars] test: frame %d, NPC car %d at (%.1f, %.1f) knocked at %.0f km/h at NPC car %d, %.1f m off%s", int(frame_number_), a, pa.x, pa.z, double(kmh5), b, double(bd), took ? "" : " - NOT TAKEN");
            } else if (frame_number_ % 120 == 0) log::infof("[cars] test: no two cars of the traffic within 60 m of each other here yet");
        }
    }
    });

    // A car's outline on the ground plan: its middle, its two axes, half its width and length.
    using Box2 = car_crash::Box;
    auto box_of = [&](const JeepState& J, const glm::mat4& B, bool cage=false) {      // (B: where it is - an NPC car's true place, below)
        float hx, z0, z1; J.body_box(hx, z0, z1);
        if (cage) cage_span(J,z0,z1);
        const glm::vec3 c(B * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f));
        Box2 b;
        b.c = glm::vec2(c.x, c.z);
        const glm::vec2 ax(B[0].x, B[0].z), az(B[2].x, B[2].z);
        if (glm::dot(ax, ax) > 1e-6f) b.ax = glm::normalize(ax);
        if (glm::dot(az, az) > 1e-6f) b.az = glm::normalize(az);
        b.hx = hx; b.hz = 0.5f * (z1 - z0);
        return b;
    };
    // How far apart two outlines are (under 0: how deep in each other) and the way from a to b.
    const auto box_gap = car_crash::gap;
    auto shoving = [&](const JeepState* c) {
        const auto it = X.shove.find(c);
        return it != X.shove.end() && (glm::dot(it->second.v, it->second.v) > 0.0025f || std::abs(it->second.w) > 0.05f);
    };

    // Once an unattended car sleeps, its old parking spot must not keep
    // a second set of kinematic traffic bodies alive across the map.
    // Keep its actual chassis, collision/impact state and ownership intact.
    const auto role=net_ ? net_->role() : net::Role::Off;
    const bool solo=role==net::Role::Off || role==net::Role::Solo;
    const bool park=sim && solo && !me.driving && !me.net_driven && !me.st.active &&
        !car_entry_busy() && !physics_->vehicle_has_pair() && !physics_->vehicle_pending_hit() &&
        glm::distance(player_.position,glm::vec3(me.st.body[3]))>(X.parked_far?175.f:225.f);
    if (park && !X.parked_far) physics_->vehicle_set_cars(nullptr,0,dt);
    X.parked_far=park;
    if (park) sim=false;

    // ---- everything that has an outline here: the players' cars, and the NPC cars that are shown
    // (race: an AI car of the dirt track's race - its own cage car, race_game.cpp; struck or leaned on, it is given
    //  its share as an impulse there: race_car_impulse)
    struct Car { JeepState* J = nullptr; glm::mat4 B{1.0f}; int agent = -1; uint32_t key = 0; glm::vec2 v{0.0f}; Box2 box, sweep; bool mover = false, target = false; bool reversing = false, race = false; float mass = 1500.0f; };
    std::vector<Car> cars;
    // (a staged crash watched on foot: round the one who watches, not round the car he left somewhere)
    const glm::vec3 at = (sim && !(crash_log && !me.driving)) ? glm::vec3(me.st.body[3]) : player_.position;
    for (size_t i = 0; i < jeep_all_.size(); ++i) {
        JeepState* c = jeep_all_[i];
        if (!c->posed || !c->loaded) continue;
        if (c->net_owner && !c->net_mine && c->net_prediction_s<0) {
            // Finish an impulse already in progress during a packet gap.
            // A stale pose may never create or restart a collision.
            glm::mat4 pose(1); glm::vec2 speed(0);
            if (!sim || !physics_->vehicle_in_pair(uint32_t(i)) ||
                !physics_->vehicle_partner_motion(uint32_t(i),pose,speed)) continue;
        }
        Car k; k.J = c; k.B = c->st.body; k.key = uint32_t(i); k.box = box_of(*c, k.B); k.mass = c->tune.mass;
        const bool mine_sim = c == jeep_ && sim;
        const bool slides = shoving(c);
        if (mine_sim || c->net_owner != 0) k.v = glm::vec2(c->st.velocity.x, c->st.velocity.z);
        else if (slides) k.v = X.shove[c].v;
        k.mover = mine_sim || (c->net_owner != 0 && c->net_driven) || slides;
        // (to be moved here: nobody simulates it, and it is this machine's - or nobody's)
        k.target = !mine_sim && !c->driving && !(c == jeep_ && c->spawned) && (c->net_mine || c->net_owner == 0);
        k.race = !mine_sim && c->net_driven && race_car_impulse(*c, glm::vec3(0.0f), glm::vec3(c->st.body[3]), false);
        if (net_ && (net_->role()==net::Role::Host || net_->role()==net::Role::Client) && !k.race && (c->driving || c->net_driven) && !c->boxes.empty()) {
            float hx,lo,hi; c->body_box(hx,lo,hi);
            cage_span(*c,lo,hi);
            float bottom=1e6f,top=-1e6f;
            for (const auto& box:c->boxes) {
                bottom=std::min(bottom,box.center.y-box.half_extents.y);
                top=std::max(top,box.center.y+box.half_extents.y);
            }
            const auto& tune=c->tune;
            const float front=.5f*(tune.wheel_pos[0].z+tune.wheel_pos[1].z);
            const float rear=.5f*(tune.wheel_pos[2].z+tune.wheel_pos[3].z);
            net_->car_geometry(c->net_key,{k.mass,hx,.5f*(hi-lo),.5f*(hi+lo),bottom,top,
                tune.com_height,glm::mix(rear,front,tune.front_weight)});
        }
        if (sim && !mine_sim && !k.race && c->net_driven && c->net_owner && !c->net_mine &&
            std::abs(k.B[3].y-me.st.body[3].y)<2.5f && glm::distance(k.box.c,glm::vec2(at.x,at.z))<40.f) {
            const auto local=box_of(me,me.st.body,physics_->vehicle_is_cage());
            const auto prev=box_of(*c,c->body_prev).c + local.c - box_of(me,me.body_prev,physics_->vehicle_is_cage()).c;
            const auto shift=car_crash::peer_contact_shift(local,k.box,prev,
                k.v-glm::vec2(me.st.velocity.x,me.st.velocity.z),c->net_jump);
            k.B[3].x+=shift.x;
            k.B[3].z+=shift.y;
            k.box.c+=shift;
        }
        cars.push_back(k);
    }
    vibe::fn_part([&] {
    for (const NpcCar& nc : npc_cars_) {
        if (nc.agent < 0 || !nc.car->posed || size_t(nc.agent) >= npc_views_.size()) continue;
        const glm::vec3 p(nc.car->st.body[3]);
        if (std::abs(p.x - at.x) > (crash_log ? 250.0f : 90.0f) || std::abs(p.z - at.z) > (crash_log ? 250.0f : 90.0f)) continue;      // (a staged crash may be further off)
        const npc::View& v = npc_views_[size_t(nc.agent)];
        Car k; k.J = nc.car; k.agent = nc.agent; k.key = 1000u + uint32_t(nc.agent); k.mass = nc.car->tune.mass;
        // (2026-12-13: WHERE IT IS DRAWN IS WHERE IT IS. Crashes round 3 moved the body and the outline from the drawn car to the
        //  agent's own place - the drawn car was a step and more of the NPC world behind it - and the body then went in
        //  jumps of that world's steps, ten a second: leaned on or pushed, it threw the driven car. The NPC world now shows a
        //  car where it is, carried on evenly between its steps - npc/car_show.h - commuters' cars too: the picture, the
        //  body for the physics, the outline for the blows and the dent are one place, moved every frame.)
        k.B = nc.car->st.body;
        k.box = box_of(*nc.car, k.B);
        k.v = glm::vec2(std::sin(v.yaw), -std::cos(v.yaw)) * v.speed;
        k.mover = std::abs(v.speed) > 0.5f;
        k.reversing = v.speed < 0.0f;
        // (2026-12-03: a car of the traffic that SLIDES after a blow - npc.cpp `knock` - moves otherwise than its
        //  view says, which knows the driver's speed only: then it goes as it was seen to move since the last frame.
        //  So a struck car that slides into a third strikes it.)
        {
            static std::vector<glm::vec3> was(size_t(npc::kMaxViews), glm::vec3(0.0f));      // (round 5: by view number - a commuter's car, past kMaxAgents, shared a slot with a traffic car and its speed was garbage)
            static std::vector<uint64_t> was_f(size_t(npc::kMaxViews), ~0ull);
            const size_t ai = size_t(nc.agent) % size_t(npc::kMaxViews);
            if (was_f[ai] + 1 == uint64_t(frame_number_)) {
                const glm::vec2 m((v.pos.x - was[ai].x) / dt, (v.pos.z - was[ai].z) / dt);
                if (glm::length(m - k.v) > 1.0f && glm::length(m) < 60.0f) { k.v = m; k.mover = glm::length(m) > 0.5f; k.reversing = false; }
            }
            was[ai] = v.pos; was_f[ai] = uint64_t(frame_number_);
        }
        cars.push_back(k);
    }
    });

    // Reserve live chassis only for the local driver's collision group.
    static const char* pair_mode = std::getenv("VIBE_SOFT_PAIR");
    // The host can keep simulating parked cars and its own traffic when
    // spectators join. Remote cages remain temporary predictions on both ends.
    const bool local_world=solo || role==net::Role::Host;
    const bool allow_pair=local_world && (!pair_mode || pair_mode[0]!='0');
    // The race owns these live chassis. Do not also create a rigid
    // proxy, promote a copy or deliver the old box impulse for a pair.
    auto* race_field=sim && me.driving && allow_pair && physics_->vehicle_is_cage() &&
        !physics_->vehicle_has_pair() ? prepare_race_field(&me) : nullptr;
    physics_->vehicle_race_field(race_field);
    auto pair_target=[&](const Car& o) {
        return allow_pair && !race_field && (o.agent>=0 ? npc_ && !npc_->replica() : !o.race && o.target);
    };
    const bool soft_pair = sim && physics_->vehicle_is_cage() && (allow_pair || physics_->vehicle_has_pair());
    auto sync_wheels = [&](uint32_t key,const JeepState& vehicle,const CarDamageState::Car& damage) {
        car_engine_health(vehicle);
        const auto& st=damage.st;
        float grip[4];
        PhysicsWorld::WheelFit fit[4]{};
        for (int w=0;w<4;++w) {
            grip[w]=st.axle_grip(w);
            fit[w]={st.align[w].toe,st.axle_camber(w,w%2 ? 1.f:-1.f),bool(st.flat&(1u<<w)),damage.running_gear.transmission(w),st.hub_bend[w],st.arm_peak[w]};
            fit[w].history=st.history[w];
            fit[w].gearbox=damage.running_gear.gearbox;
            fit[w].arch_rub=st.arch_contact(w,vehicle.tune.wheel_pos[w],vehicle.wheel_radius);
            fit[w].spoiler_loss=st.aero_damage(w>=2);
            if (!w) fit[w].impressions=st.impressions;
            if (env_ && vehicle.surf_kind[w]==0)
                fit[w].water=std::clamp(std::max(env_->wet,env_->rain*1.5f),0.f,1.f);
        }
        physics_->vehicle_pair_wheels(key,st.lost>>car_damage::kWheelBit,grip,fit);
    };
    auto activate_pair = [&](const Car& o, float yaw_rate) {
        const uint32_t driver=o.agent<0 && !o.race && o.J->net_driven && !o.J->net_mine ? o.J->net_owner : 0;
        if (driver ? (!sim || (pair_mode && pair_mode[0]=='0') || !physics_->vehicle_is_cage() || o.J->net_jump) : (!soft_pair || !pair_target(o))) return false;
        if (physics_->vehicle_in_pair(o.key)) return true;
        if (physics_->vehicle_pair_full()) return false;
        auto* damage = cdmg_ ? cdmg_->car(*o.J, false) : nullptr;
        std::vector<float> lengths;
        if (damage) {
            lengths.reserve(damage->st.cage.beams.size());
            for (const auto& beam:damage->st.cage.beams) lengths.push_back(beam.rest);
        }
        const bool active=physics_->vehicle_start_pair(o.key, o.J->tune, o.B, {o.v.x,driver ? o.J->st.velocity.y:0.0f,o.v.y}, yaw_rate,
                                                       damage ? &damage->st.cage.pos : nullptr,lengths,driver);
        if (active && cdmg_) {
            cdmg_->car(me,true);
            if (auto* partner=cdmg_->car(*o.J,true)) sync_wheels(o.key,*o.J,*partner);
        }
        return active;
    };
    // ---- 1. the others as bodies for the simulated car
    if (net_) {
        net::CrashDecision hit;
        while (net_->take_crash(hit)) {
            const float age=float(net_->car_time_ms()-hit.stamp)*.001f;
            if (age<-.12f || age>.72f) continue;
            const int side=hit.driver[0]==net_->id() ? 0 : (hit.driver[1]==net_->id() ? 1:-1);
            if (side>=0 && sim && me.driving && me.net_key==hit.key[side]) {
                for (const Car& o:cars) if (o.agent<0 && !o.race && o.J->net_driven &&
                   o.J->net_key==hit.key[1-side] && o.J->net_owner==hit.driver[1-side] && !o.J->net_jump) {
                    const glm::vec2 J(hit.impulse[0],hit.impulse[1]);
                    if (hit.closing>0) {
                        const auto self=box_of(me,me.st.body,true);
                        const float range=self.hz+self.hx+1.f+std::max(age,0.f)*(glm::length(me.st.velocity)+hit.closing);
                        if (glm::distance(self.c,glm::vec2(hit.point[0],hit.point[2]))>range) continue;
                    }
                    physics_->vehicle_confirm_crash(o.key,o.J->net_owner,hit.sequence,age,side ? J:-J,hit.yaw[side],hit.closing==0);
                }
            }
            const glm::vec3 point(hit.point[0],hit.point[1],hit.point[2]);
            if (hit.closing>6 && age<.38f && gpup::on() && glm::distance(point,at)<90.f) {
                gpup::Burst sparks; sparks.kind=gpup::Spark;
                sparks.count=uint32_t(std::clamp(std::sqrt(hit.energy)*.09f,4.f,54.f));
                sparks.pos=point; sparks.pos_jit=glm::vec3(.11f);
                sparks.vel=glm::vec3(-hit.normal[1]*hit.slide*.2f,2.f,hit.normal[0]*hit.slide*.2f);
                sparks.vel_jit=std::min(hit.closing*.35f,8.f);
                sparks.size=.007f; sparks.life=.32f; sparks.life_jit=.5f;
                sparks.color={1.f,.62f,.22f}; sparks.opacity=1;
                sparks.floor_y=car_ground(point.x,point.z)-.02f;
                gpup::emit(sparks);
            }
        }
    }
    if (sim) {
        std::vector<PhysicsWorld::CarBody> bodies;
        for (const Car& k : cars) {
            if (k.J == jeep_ || k.J->boxes.empty()) continue;
            if (race_field && race_field->contains(k.J)) continue;
            const glm::vec3 p(k.J->st.body[3]);
            if (std::abs(p.x - at.x) > 70.0f || std::abs(p.z - at.z) > 70.0f || std::abs(p.y - at.y) > 30.0f) continue;
            PhysicsWorld::CarBody b;
            b.key = k.key; b.body = k.B; b.boxes = k.J->boxes.data(); b.n_boxes = k.J->boxes.size();
            b.allow_pair = pair_target(k);
            if (k.agent < 0 && !k.race && k.J->net_owner && k.J->net_driven && !k.J->net_mine) {
                b.driver = k.J->net_owner;
                b.peer_offset = {k.B[3].x-k.J->st.body[3].x, k.B[3].z-k.J->st.body[3].z};
                b.velocity = k.J->st.velocity;
                b.angular = k.J->st.angular_velocity;
                b.reset = k.J->net_jump;
            }
            bodies.push_back(b);
        }
        // (the aircraft on the ground: solid for the driven car as the cars are)
        if (spacejet_) for (size_t i = 0; i < spacejet_->flights.size(); ++i) {
            const SpacejetFlight& f = spacejet_->flights[i];
            if (f.taxi < 0) continue;
            if (std::abs(f.pos.x - at.x) > 70.0f || std::abs(f.pos.z - at.z) > 70.0f || std::abs(f.pos.y - at.y) > 30.0f) continue;
            PhysicsWorld::CarBody b;
            if (static uint32_t told = 0; !(told & (1u << (uint32_t(f.taxi) & 31u)))) {
                told |= 1u << (uint32_t(f.taxi) & 31u);
                log::infof("[taxi] aircraft %d at (%.1f, %.1f, %.1f) is a solid body for the driven car at (%.1f, %.1f, %.1f)", f.taxi, f.pos.x, f.pos.y, f.pos.z, at.x, at.y, at.z);
            }
            b.key = 5000u + uint32_t(f.taxi); b.body = aircraft_body(f.pos, f.fwd);
            b.boxes = aircraft_boxes().data(); b.n_boxes = aircraft_boxes().size();
            bodies.push_back(b);
        }
        physics_->vehicle_set_cars(bodies.data(), bodies.size(), dt);
        // (ROUND 6: A CAR ABOUT TO BE STRUCK IS A BODY OF FINITE MASS BEFORE THE TOUCH. The handover below comes when the two boxes
        //  overlap - a frame after the cage first met the other as a kinematic wall: at 90 km/h that frame took 10 m/s off the striker
        //  at once, the "hard first 50 ms" of rounds 4 and 5. Now a car that the driven car closes on above kDynamicClosing and will reach
        //  within two frames is made the body ahead of the touch.)
        if (physics_->vehicle_is_cage()) {
            const Car* M = nullptr;
            for (Car& k : cars) {
                if (k.J==jeep_) M=&k;
                else if (soft_pair && !k.J->net_driven && physics_->vehicle_partner_motion(k.key,k.B,k.v))
                    k.box=box_of(*k.J,k.B);
                k.sweep=(soft_pair || k.J==jeep_ || k.J->net_driven) && glm::distance(k.box.c,glm::vec2(at.x,at.z))<70.0f
                    ? box_of(*k.J,k.B,true) : k.box;
            }
            auto peer=[](const Car& o) {
                return o.agent<0 && !o.race && o.J->net_driven && o.J->net_owner && !o.J->net_mine;
            };
            auto eligible=[&](const Car& o) {
                return peer(o) || o.agent>=0 || (!o.race && !o.J->driving && (o.J->net_mine || o.J->net_owner==0));
            };
            // Check both axes of each car throughout the approach. A close
            // pass in the next lane should not reserve a live chassis.
            struct Approach { const Car* car; float time, closing; };
            std::vector<Approach> imminent;
            if (M) for (const Car& O : cars) {
                if (O.J==jeep_ || !eligible(O) || (peer(O) && O.J->net_prediction_s<0)) continue;
                const glm::vec2 d = O.sweep.c - M->sweep.c;
                const float dl = glm::length(d);
                if (dl < 1e-3f) continue;
                const float horizon=peer(O) ? std::clamp(2.f*dt+.15f*O.J->net_prediction_s,.04f,.085f):2.f*dt;
                if (dl > 12.0f) {
                    const auto radius = [](const Box2& box) { return std::sqrt(box.hx*box.hx + box.hz*box.hz); };
                    if (dl > radius(M->sweep) + radius(O.sweep) + horizon*glm::length(M->v-O.v) + .15f) continue;
                }
                glm::vec2 n(0.0f);
                const float gap = box_gap(M->sweep, O.sweep, n);
                const float closing = glm::dot(M->v - O.v, n);
                if (peer(O)) {
                    // Include rolling side contact and cars approaching a stationary player.
                    if (gap > .08f + std::max(0.f, closing) * horizon || (gap>0 && closing<.05f)) continue;
                } else if (closing < (soft_pair ? 0.05f : crumple::kDynamicClosing) || gap > closing * 2.0f * dt + 0.15f) continue;
                if (std::abs(O.B[3].y - M->B[3].y) > 2.5f) continue;
                const float toi=soft_pair || peer(O) ? car_crash::time_of_impact(M->sweep,M->v,O.sweep,O.v,horizon,peer(O) ? .08f:.15f) : 0.0f;
                if (toi>=0) imminent.push_back({&O,toi,closing});
            }
            std::sort(imminent.begin(),imminent.end(),[](const Approach& a,const Approach& b) {
                if (a.time!=b.time) return a.time<b.time;
                if (a.closing!=b.closing) return a.closing>b.closing;
                return a.car->key<b.car->key;
            });
            for (const auto& approach : imminent) {
                const Car& O=*approach.car;
                float hx, z0, z1; O.J->body_box(hx, z0, z1);
                const glm::vec3 com(O.B * glm::vec4(0.0f, O.J->tune.com_height, 0.5f * (z0 + z1), 1.0f));
                if (peer(O)) {
                    // Predict the peer's share locally until the first post-impact update.
                    // Neither machine may claim the other player's car.
                    if (activate_pair(O,O.J->st.angular_velocity.y)) continue;
                    const float hold = std::clamp(O.J->net_prediction_s + .055f, .08f, .23f);
                    physics_->vehicle_car_crash(O.key, O.mass, car_crash::plate_inertia(O.mass, O.box.hx, O.box.hz),
                        com, O.J->st.velocity, O.J->st.angular_velocity.y, O.B, hold, O.box.hx, O.box.hz, 0.f, O.J->tune.com_height);
                    continue;
                }
                float w0 = 0.0f;
                if (const auto it = X.shove.find(O.J); it != X.shove.end()) w0 = it->second.w;
                if (activate_pair(O,w0) || approach.closing < crumple::kDynamicClosing) continue;
                physics_->vehicle_car_crash(O.key, O.mass, car_crash::plate_inertia(O.mass, O.sweep.hx, O.sweep.hz), com, glm::vec3(O.v.x, 0.0f, O.v.y), w0, O.B, 1.2f, O.sweep.hx, O.sweep.hz, 0.0f, O.J->tune.com_height);
            }
            // Follow only vehicles that are about to touch a live chassis.
            // Re-evaluate after promotion for a tightly packed queue. Use
            // the solved velocity, since the traffic view can be a tick old.
            // Clients may follow a second driven peer along the chain.
            // pair_target still restricts parked/NPC ownership to the host.
            if (physics_->vehicle_has_pair() && !(pair_mode && pair_mode[0]=='0')) {
                // A missing proxy or a car already on the plate solver
                // must not block a different impact in the same frame.
                std::vector<const Car*> rejected;
                while (!physics_->vehicle_pair_full()) {
                    const Car* next=nullptr;
                    float earliest=2.0f;
                    for (const Car& live : cars) {
                        if (live.J==jeep_ || !physics_->vehicle_in_pair(live.key)) continue;
                        for (const Car& other : cars) {
                            if (other.J==jeep_ || physics_->vehicle_in_pair(other.key)) continue;
                            if (peer(other)) {
                                if (other.J->net_prediction_s<0) continue;
                            } else if (!pair_target(other)) continue;
                            if (std::abs(live.B[3].y-other.B[3].y)>2.5f ||
                                glm::distance(live.sweep.c,other.sweep.c)>live.sweep.hz+other.sweep.hz+5.0f) continue;
                            glm::vec2 n(0);
                            const float gap=box_gap(live.sweep,other.sweep,n);
                            const float closing=glm::dot(live.v-other.v,n);
                            // The next car can still be stationary while the
                            // incoming load is travelling through the queue.
                            // Reserve only a narrow gap along the impact path.
                            float time=-1.0f;
                            if (gap<=0.15f+closing*2.0f*dt && (closing>=0.05f || gap<=0.08f))
                                time=car_crash::time_of_impact(live.sweep,live.v,other.sweep,other.v,2.0f*dt,0.15f);
                            if (time<0 && M && !imminent.empty() && gap<=0.5f && closing>=-0.1f &&
                                glm::dot(live.sweep.c-M->sweep.c,n)>0.0f && std::abs(glm::dot(n,live.sweep.az))>0.9f) {
                                const float incoming=glm::dot(M->v-other.v,n);
                                if (incoming>8.0f && gap<=0.15f+incoming*2.0f*dt)
                                    time=2.0f*dt+std::max(gap,0.0f)/incoming;
                            }
                            if (time<0 || (next && (time>earliest || (time==earliest && other.key>=next->key)))) continue;
                            if (std::find(rejected.begin(),rejected.end(),&other)!=rejected.end()) continue;
                            next=&other;
                            earliest=time;
                        }
                    }
                    if (!next) break;
                    const auto shove=X.shove.find(next->J);
                    if (!activate_pair(*next,peer(*next) ? next->J->st.angular_velocity.y : (shove==X.shove.end() ? 0.0f : shove->second.w))) rejected.push_back(next);
                }
            }
        }
    }

    // ---- 2. who strikes whom
    const bool authority = !npc_ || !npc_->replica();
    // CRASHES ROUND 4 (2026-12-14; docs/ARCHITECTURE.md): what the driven car's cage pushed into a car of finite mass over the
    // last steps (PhysicsWorld::vehicle_car_crash) goes to that car's owner frame by frame - an NPC car's to the NPC engine (as a
    // crash slide: its driver's speed goes into it), a players' car that stands to its slide here. So both cars change speed over
    // the crush, as the cage's crumple zone gives, not in one frame.
    // speed, its deceleration, pitch, roll and height, and where the car it struck is ("[crash4] t ...")
    static const bool log4 = std::getenv("VIBE_LOG_CRASH4") != nullptr;      // VIBE_LOG_CRASH4=1: the driven car frame by frame for 1.5 s after its first blow (crashes round 4: speed, g, pitch, roll, the struck car)
    static float t4 = -1.0f, v4 = 0.0f; static const JeepState* o4 = nullptr; static glm::vec3 o4p(0.0f), me4(0.0f);
    if (log4 && sim && t4 >= 0.0f && t4 < 1.5f) {
        const glm::vec3 f = -glm::vec3(me.st.body[2]), u = glm::vec3(me.st.body[1]);
        const float v = glm::length(glm::vec2(me.st.velocity.x, me.st.velocity.z));
        const glm::vec3 op = o4 ? glm::vec3(o4->st.body[3]) : glm::vec3(0.0f);
        log::infof("[crash4] t %.3f s: driven %.2f m/s (%.1f g), pitch %+.1f roll %.1f deg, up %.2f m, moved %.2f m; struck car %.2f m from where it stood, %.2f m from the driven; NPC crash-slide pieces %d, refused by the guard %d",
                   double(t4), double(v), double((v4 - v) / dt / 9.81f), double(glm::degrees(std::asin(std::clamp(f.y, -1.0f, 1.0f)))), double(glm::degrees(std::acos(std::clamp(u.y, -1.0f, 1.0f)))),
                   double(me.st.body[3].y - me4.y), double(glm::distance(glm::vec2(me.st.body[3].x, me.st.body[3].z), glm::vec2(me4.x, me4.z))), double(glm::distance(op, o4p)), double(glm::distance(op, glm::vec3(me.st.body[3]))), [] { int a = 0, b = 0; npc::crash_slide_counts(a, b); return a; }(), [] { int a = 0, b = 0; npc::crash_slide_counts(a, b); return b; }());
        t4 += dt; v4 = v;
    }
    if (sim && physics_) {
        static std::vector<PhysicsWorld::CarPush> pushes;
        physics_->vehicle_take_car_pushes(pushes);
        for (const PhysicsWorld::CarPush& p : pushes) {
            {   // (round 5: its tilt, as the cage has it)
                const void* car = p.key < jeep_all_.size() ? static_cast<const void*>(jeep_all_[p.key]) : nullptr;
                for (const NpcCar& nc : npc_cars_) if (p.key >= 1000u && nc.agent == int(p.key - 1000u)) car = nc.car;
                if (car) {
                    CarTilt& T = X.tilt[car];
                    const JeepState* J = static_cast<const JeepState*>(car);
                    if (T.fed == 0) { float hx, z0, z1; J->body_box(hx, z0, z1); T.zmid = 0.5f * (z0 + z1); T.c.mass = J->tune.mass; T.c.com_h = J->tune.com_height; T.c.half_track = 0.85f * hx; T.c.half_wb = 0.31f * (z1 - z0); }
                    T.s.pitch = p.pitch; T.s.roll = p.roll; T.s.wp = p.wp; T.s.wr = p.wr; T.s.lying = p.lying; T.fed = frame_number_; T.plate = p.body;
                    T.handoff={};
                    if (p.soft) {
                        T.ground.w=-1e9f;
                        // The final push owns the last full pose. Release it once,
                        // after the physics world removes the partner. Never
                        // declare a wreck while a live rollover is still in flight.
                        if (!physics_->vehicle_in_pair(p.key)) {
                            const auto& motion=p.soft->motion;
                            const auto back=glm::vec3(motion.body[2]);
                            const float yaw=std::atan2(back.x,back.z);
                            T.plate=car_on_ground(*J,glm::vec3(motion.body[3]),yaw);
                            T.ground=glm::vec4(glm::vec3(T.plate[3]),yaw);
                            T.s=T.handoff.capture(T.plate,motion.body,motion.angular_velocity);
                            if (T.sent<=-2.f) T.sent=-1.f;
                        }
                    }
                    if (p.key < 5000u) {      // (ROUND 8: a car the cage pushes - of the traffic or a players' - is drawn where the cage has it NOW - its own placing came before this in the frame and drew last frame's place: 0.57 m a frame at 124 km/h closing, 0.36 m of drawn overlap)
                        JeepState& NJ = *const_cast<JeepState*>(J);
                        const PhysicsWorld::VehicleState was = NJ.st;
                        if (p.soft) {
                            NJ.st = p.soft->motion;
                            // The shell already carries the structural crush. Add only
                            // sheet-metal detail and abrasion at the loaded material.
                            if (cdmg_ && (p.soft->strongest>3.f || p.soft->bang_speed>0 || p.soft->debris_speed>0)) {
                                if ((p.soft->bang_speed>0 || p.soft->slip>1.2f) && cdmg_->bangs.size()<32)
                                    cdmg_->bangs.push_back({p.at,p.soft->bang_speed,p.soft->slip});
                                if (p.soft->debris_speed>0 && cdmg_->fx_hits.size()<16)
                                    cdmg_->fx_hits.push_back({p.at,-p.n_in,p.soft->debris_speed});
                                auto finish = [&](JeepState& owner,glm::vec3 point,glm::vec3 inward) {
                                    auto* damage = cdmg_->car(owner,true);
                                    // A downstream impact or a landing can change the
                                    // other car's speed without loading this contact.
                                    if (damage) damage->last_closing=std::max(damage->last_closing,
                                        p.soft->debris_speed);
                                    if (damage && car_damage::contact_mark(damage->st,point,
                                            glm::transpose(glm::mat3(owner.st.body))*inward,
                                            p.soft->strongest,p.soft->slip)) ++damage->changes;
                                };
                                finish(me,p.soft->skin_a,-p.n_in);
                                finish(NJ,p.soft->skin_b,p.n_in);
                            }
                            if (cdmg_ && !p.soft->impacts.empty()) {
                                cdmg_->struck_t=0.3f;
                                if (auto* damage=cdmg_->car(NJ,true)) {
                                    damage->last_closing=std::max(damage->last_closing,p.peak);
                                    for (const auto& hit : p.soft->impacts)
                                        if (car_damage::contact_mark(damage->st,hit.point,
                                            glm::transpose(glm::mat3(NJ.st.body))*hit.inward,hit.strength,hit.slip))
                                            ++damage->changes;
                                }
                            }
                            if (cdmg_) {
                                if (!p.soft->driver_dents.empty())
                                    if (auto* damage=cdmg_->car(me,true))
                                        if (car_damage::skin_marks(damage->st,p.soft->driver_dents)) ++damage->changes;
                                bool bent=false;
                                for (int w=0;w<4;++w)
                                    bent |= p.soft->partner_hub[w]!=glm::vec3(0) || p.soft->partner_arms[w]>0;
                                bool worn=false;
                                for (const auto& h:p.soft->history) worn |= h.changed();
                                if (bent || worn || p.soft->impressions[0].mm || !p.soft->partner_dents.empty()) {
                                    if (auto* damage=cdmg_->car(NJ,true)) {
                                        if (damage->st.panels(p.soft->impressions)) ++damage->changes;
                                        if (worn && damage->st.remember(p.soft->history)) {
                                            damage->net_sent=~0u;
                                            damage->placed_dirty=true;
                                        }
                                        if (bent && car_damage::hub_damage(damage->st,p.soft->partner_hub,NJ.tune.wheel_pos,p.soft->partner_arms)) {
                                            damage->net_sent=0xFFFFFFFFu;
                                            damage->placed_dirty=true;
                                            sync_wheels(p.key,NJ,*damage);
                                        }
                                        if (car_damage::skin_marks(damage->st,p.soft->partner_dents)) ++damage->changes;
                                    }
                                }
                            }
                            if (cdmg_ && !p.soft->nodes.empty()) {
                                auto* damage = cdmg_->car(NJ,true);
                                if (damage && damage->st.cage.pos.size() == p.soft->nodes.size() &&
                                    damage->st.cage.beams.size() == p.soft->rest.size()) {
                                    damage->st.cage.pos = p.soft->nodes;
                                    for (size_t i=0; i<p.soft->rest.size(); ++i) damage->st.cage.beams[i].rest = p.soft->rest[i];
                                    car_damage::shell_damage(damage->st,NJ.tune.wheel_pos,NJ.tune.wheel_radius);
                                    // Let the same yielding beams damage nearby parts on either vehicle.
                                    if (!p.soft->point_load.empty())
                                        car_damage::overload(damage->st, damage->model->pieces, p.soft->nodes,
                                            p.soft->point_load, car_damage::kHpPerMetre, &p.soft->beam_load);
                                    ++damage->st.gen; ++damage->changes;
                                    sync_wheels(p.key,NJ,*damage);
                                    damage->placed_dirty = true;
                                }
                            }
                        } else {
                            NJ.st.body = p.body * crash_tilt_m(X.tilt, &NJ);
                            for (int w = 0; w < 4; ++w) {
                                NJ.st.rolling_scale[w]=0;
                                NJ.st.wheel[w]=NJ.st.body*glm::translate(glm::mat4(1),NJ.wheel_pos[w]);
                            }
                        }
                        NJ.body_prev = was.body;
                        if (net_ && p.key >= 1000u && (p.contacts > 0 || (p.soft && !p.soft->impacts.empty())))
                            net_->traffic().touch(int(p.key-1000u),frame_clock_s_);
                        if (NJ.shuttle_slot < 0 || NJ.shuttle_hit || p.contacts > 0 || (p.soft && !p.soft->impacts.empty()))
                            jeep_place(NJ, was, dt);
                    }
                    // (ROUND 6: THE DRAWN DENTS FOLLOW THE CRUSH - each car's share of the pair's crush, engine/crumple.h. Where the drawn dent is
                    //  8 cm and more short of it, a blow at the contact deepens it - the dent crush_depth gives that closing; so the two crushed
                    //  shapes meet instead of passing into each other: a 90 km/h head-on was 1 - 1.5 m in at its nearest, round 5)
                    if (!p.soft && cdmg_ && p.contacts > 0 && glm::dot(p.n_in, p.n_in) > 0.5f) {
                        auto top_up = [&](JeepState& J, float want, float& drawn, glm::vec3 n_out, int agent) {
                            const float extra = want - drawn;
                            if (extra < 0.08f) return;
                            const float closing = std::min(20.0f, 2.0f + extra / (car_damage::kDentShare * 0.0168f));      // (round 7: 20 m/s a blow at most - a 124 km/h head-on topped the jeep up by 1.4 m in a few blows and folded it in half)
                            if (agent >= 0) car_npc_impact(agent, p.at, n_out, closing, true);
                            else cdmg_->hit(J, p.at, n_out, closing, 0.0f, "the crush of a crash (round 6)");
                            drawn = want;
                        };
                        const int ag = p.key >= 1000u && p.key < 5000u ? int(p.key - 1000u) : -1;
                        // (ROUND 7: THE STRUCK CAR FOLDS BY ITS OWN BEAMS - a cage_car of its own for the crash's seconds (its kind's cage, tune),
                        //  standing on the ground (StruckGround), given at the contact what the driven car's cage gave it - that push at the
                        //  contact and the same back at its centre (it is the plate that moves it: its own cage only folds), more where its
                        //  crush falls behind the pair's share (crumple.h): its beams yield, the bend goes into its drawn damage as the driven
                        //  car's does. off by default since round 9 - VIBE_CRASH_CAGE7=1 turns it on.)
                        static const bool no_cage7 = [] { const char* e = std::getenv("VIBE_CRASH_CAGE7"); return !(e && e[0] == '1'); }();      // VIBE_CRASH_CAGE7=1: a struck car folds by a beam cage of its own (crashes round 7); off by default since round 9 - its drawn crush is the footprint's (exact), and in the round-9 offset run its own cage squashed the struck roadster flat
                        JeepState& SJ = *const_cast<JeepState*>(J);
                        bool caged = false;
                        if (!no_cage7 && SJ.tune.cage_nodes.size() >= 8 && SJ.tune.cage_beams.size() >= 8) {
                            int live = 0; for (const auto& kv : X.tilt) if (kv.second.cage) ++live;
                            if (!T.cage && live < kMaxStruckCages && T.cage_in >= 0.0f) {
                                cage_car::Params P; P.d = SJ.tune; P.nodes = SJ.tune.cage_nodes; P.beams = SJ.tune.cage_beams; P.chassis_k = SJ.tune.chassis_k; P.chassis_damp = SJ.tune.chassis_damp;
                                glm::mat4 pose = p.body; pose[3].y += 0.05f;
                                T.cage = std::make_shared<cage_car::Car>();
                                T.cage->init(P, pose); T.cage->input(0.0f, 0.0f, 1.0f, 1.0f, 0.0f); T.cage_in = 0.0f;
                                if (log4) log::infof("[crash7]   %s folds by its own cage (%zu points, %zu beams)", SJ.dir.c_str(), P.nodes.size(), P.beams.size());
                            }
                            if (T.cage) {
                                caged = true; T.cage_t = 0.0f;
                                const auto t0 = std::chrono::steady_clock::now();
                                cage_car::Car& K = *T.cage;
                                const glm::mat4 toK = K.pose() * glm::inverse(p.body);      // (the plate's frame -> where its cage stands)
                                const glm::vec3 at(toK * glm::vec4(p.at, 1.0f)), nin = glm::normalize(glm::vec3(toK * glm::vec4(p.n_in, 0.0f)));
                                float J = 0.0f;      // (round 8: only what its fold lags the pair's share - the plate's whole push on top folded it 1.28 m for a share of 0.60)
                                J += std::min(SJ.tune.mass * 3.0f, 12000.0f * std::max(0.0f, p.crush_b - T.cage_in));      // (behind the pair's share: pushed on)
                                if (J > 1.0f) { K.local_impulse(nin * J, at, 0.6f); K.local_impulse(-nin * J, at + nin * 3.0f, 1.2f); }      // (round 7: the same back on the same line, at its far end - a squeeze with no turn in it: back at its centre the push tipped the cage on to its roof in the 124 km/h run and its bend was drawn upside down)
                                StruckGround G; G.h = [&](float x, float z) { return surface(x, z); };
                                K.step(dt, G);
                                std::vector<glm::vec3> local; std::vector<float> rest;
                                bool sane = K.rotation()[1].y > 0.85f;      // (round 7: its own cage is only a shape - one that tipped over is no shape to draw: let go, the top-up blow from here)
                                if (!sane) { T.cage.reset(); caged = false; T.cage_in = -1.0f; }      // (cage_in -1: given up - not made again for this crash)
                                if (sane && K.take_bent(local, rest))
                                    if (auto* C = cdmg_->car(SJ, true); C && local.size() == C->st.cage.pos.size() && rest.size() == C->st.cage.beams.size()) {
                                        C->st.cage.pos = local;
                                        for (size_t b = 0; b < rest.size(); ++b) C->st.cage.beams[b].rest = rest[b];
                                        { const glm::vec3 wp[4] = { SJ.wheel_pos[0], SJ.wheel_pos[1], SJ.wheel_pos[2], SJ.wheel_pos[3] }; car_damage::align_from_bend(C->st, wp); }
                                        ++C->st.gen; ++C->changes;
                                        // (how far it has folded where it is struck: the most a point within 0.6 m of the contact moved in)
                                        const glm::vec3 la(glm::inverse(p.body) * glm::vec4(p.at, 1.0f)), ln = glm::normalize(glm::vec3(glm::inverse(p.body) * glm::vec4(p.n_in, 0.0f)));
                                        for (size_t q = 0; q < local.size() && q < SJ.tune.cage_nodes.size(); ++q)
                                            if (glm::distance(SJ.tune.cage_nodes[q], la) < 0.6f) T.cage_in = std::max(T.cage_in, glm::dot(local[q] - SJ.tune.cage_nodes[q], ln));
                                        T.dent = std::max(T.dent, T.cage_in);
                                    }
                                if (log4) log::infof("[crash7]   its own cage: folded %.2f m where struck (the pair's share %.2f), %.3f ms", double(T.cage_in), double(p.crush_b),
                                                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                            }
                        }
                        // (ROUND 8: THE DRAWN DENT IS THE PHYSICAL CRUSH. Its face toward the driven car is crushed in by ITS share of the pair's
                        //  crush, flat, where the two touch (car_damage::crush_plane) - exactly what the cage's hard contact holds it out of; the
                        //  driven car's own share is in its cage's nodes (cage_car crush_and_hold) and drawn from there. No top-up blows: round 6/7's
                        //  drew more or less than the physics had, and the meshes overlapped. The drawn overlap of the two is measured and logged.)
                        (void)caged; (void)ag;
                        if (auto* C = cdmg_->car(SJ, true); C && glm::dot(p.n_in, p.n_in) > 0.5f) {
                            const glm::mat4 inv = glm::inverse(SJ.st.body);
                            const glm::vec3 nl0(inv * glm::vec4(-p.n_in, 0.0f)), al(inv * glm::vec4(p.at, 1.0f));
                            const glm::vec3 nl = glm::length(glm::vec2(nl0.x, nl0.z)) > 1e-3f ? glm::normalize(glm::vec3(nl0.x, 0.0f, nl0.z)) : glm::vec3(0.0f, 0.0f, -1.0f);      // (round 9: level - a contact turned up the ramp crushed the struck roadster flat from above in the offset run)
                            // (ROUND 9: only where the driven car is - the footprint across its face, tapering 0.3 m beyond - as the physics holds it)
                            const glm::vec3 fw = p.fp1 - p.fp0;
                            if (glm::length(glm::vec2(fw.x, fw.z)) > 0.02f) {
                                const glm::vec3 tl = glm::normalize(glm::vec3(inv * glm::vec4(glm::normalize(glm::vec3(fw.x, 0.0f, fw.z)), 0.0f)));
                                const float ua = glm::dot(glm::vec3(inv * glm::vec4(p.fp0, 1.0f)), tl), ub = glm::dot(glm::vec3(inv * glm::vec4(p.fp1, 1.0f)), tl);
                                // (round 9: counted from its BOX - what the physics holds - not its drawn face: where the drawn nose stands out past the box, by that much more; the
                                //  low roadster's drawn nose stood 0.2 - 0.4 m into the jeep through every crush)
                                float hx = 1.0f, z0 = -2.2f, z1 = 2.2f; SJ.body_box(hx, z0, z1);
                                float boxf = -1e9f, drawf = -1e9f;
                                for (float sx : { -hx, hx }) for (float sz : { z0, z1 }) boxf = std::max(boxf, glm::dot(glm::vec3(sx, 0.0f, sz), glm::vec3(nl.x, 0.0f, nl.z)));
                                for (const glm::vec3& r0 : C->st.cage.rest) drawf = std::max(drawf, glm::dot(glm::vec3(r0.x, 0.0f, r0.z), glm::vec3(nl.x, 0.0f, nl.z)));
                                const float out = std::clamp(drawf - boxf, 0.0f, 0.3f);
                                // (round 10: only while its crush grows - the face then met. Turning after the blow, every face it showed the jeep was crushed by its whole share in turn, and
                                //  the struck roadster ended a flat sliver on the road, round 9's offset runs)
                                if (p.crush_b > T.cb_drawn + 1e-3f) {
                                    if (car_damage::crush_footprint(C->st.cage, nl, tl, std::min(ua, ub), std::max(ua, ub), 0.3f, p.crush_b + out)) { ++C->st.gen; ++C->changes; }
                                    T.cb_drawn = p.crush_b;
                                }
                            }
                            (void)al;
                            if (auto* M = cdmg_->car(me, false); M && !M->morph_pending) {      // (ROUND 8: the driven car's bend read NOW - its damage tick read it before this frame's step: a frame behind, 0.2 - 0.4 m of drawn overlap at 124 km/h)
                                std::vector<glm::vec3> loc; std::vector<float> rst;
                                if (physics_->vehicle_take_cage_bent(loc, rst) && loc.size() == M->st.cage.pos.size() && rst.size() == M->st.cage.beams.size()) {
                                    M->st.cage.pos = loc;
                                    for (size_t b = 0; b < rst.size(); ++b) M->st.cage.beams[b].rest = rst[b];
                                    ++M->st.gen; ++M->changes;
                                }
                            }
                            if (auto* M = cdmg_->car(me, false)) {
                                const float ov = car_damage::cage_overlap(M->st.cage, me.st.body, C->st.cage, SJ.st.body);
                                T.vis = std::max(T.vis, ov);
                                if (log4 || std::getenv("VIBE_LOG_CRASH8")) log::infof("[crash8]   physical overlap past the crushed surfaces %.3f m; drawn overlap now %.3f m (most %.3f m); crush striker %.2f struck %.2f m; the footprint %.2f m wide", double(p.overlap), double(ov), double(T.vis), double(p.crush_a), double(p.crush_b), double(glm::length(glm::vec2(p.fp1.x - p.fp0.x, p.fp1.z - p.fp0.z))));      // VIBE_LOG_CRASH8=1: the drawn overlap of the two crashed cars, frame by frame (crashes round 8)
                            }
                        }
                    }
                }
            }
            if (static const bool lg7 = std::getenv("VIBE_LOG_CRASH7") != nullptr; lg7) log::infof("[crash7] frame %llu: car %u a body of finite mass - %d contacts, its plate at (%.2f, %.2f), the driven car at (%.2f, %.2f)", (unsigned long long)frame_number_, p.key, p.contacts, double(p.body[3].x), double(p.body[3].z), double(me.st.body[3].x), double(me.st.body[3].z));      // VIBE_LOG_CRASH7=1: every frame, every car the driven car's cage has as a body of finite mass (crashes round 7)
            if (glm::length(p.dv) < 1e-3f && std::abs(p.dw) < 1e-3f) continue;
            if (p.key >= 1000u && p.key < 5000u) {
                const int agent = int(p.key - 1000u);
                if (authority) { if (npc_) npc_->push_car(agent, glm::vec3(p.dv.x, 0.0f, p.dv.z), -p.dw, true); }
                else if (net_) {
                    net::Event e{};
                    e.kind = net::Event::NpcCarPush; e.from = net_->id(); e.to = uint32_t(agent);
                    e.a[0] = p.dv.x; e.a[2] = p.dv.z; e.b[0] = -p.dw;
                    e.v = 1.f; // Part of a crush. Transfer the moving driver's speed on the first piece.
                    net_->send_event(e);
                }
            } else if (p.key < jeep_all_.size()) {
                JeepState* c = jeep_all_[p.key];
                if (c == jeep_ || c->driving) continue;
                CarTrafficState::Shove& S = X.shove[c];
                if (!c->net_mine) { c->net_mine = true; c->net_owner = 0; c->net_driven = false; c->net_send = 0.0f; S.claim = 1.5f; }
                S.v += glm::vec2(p.dv.x, p.dv.z); S.w = std::clamp(S.w + p.dw, -3.5f, 3.5f);
                if (p.soft) { S.v = {p.soft->motion.velocity.x,p.soft->motion.velocity.z}; S.w = p.soft->motion.angular_velocity.y; }
                S.loose = npc::car_slide::rule().loose_time;
            }
            if (log4) { const JeepState* oc = p.key < jeep_all_.size() ? jeep_all_[p.key] : nullptr; for (const NpcCar& nc : npc_cars_) if (p.key >= 1000u && nc.agent == int(p.key - 1000u)) oc = nc.car;
                if (oc) log::infof("[crash4]   push %.2f m/s, %d contacts, crushed %.2f of %.2f m%s; the plate %.2f m from the drawn car (plate at %.2f, %.2f; drawn %.2f, %.2f)", double(glm::length(p.dv)), p.contacts, double(p.crushed), double(p.zone), p.unload ? " (unloading)" : "", double(glm::distance(glm::vec2(p.body[3].x, p.body[3].z), glm::vec2(oc->st.body[3].x, oc->st.body[3].z))), double(p.body[3].x), double(p.body[3].z), double(oc->st.body[3].x), double(oc->st.body[3].z)); }
            if (log4) log::infof("[crash7]   what rolled it so far (rad/s): its contact %+.2f, its tyres' scrub %+.2f, a kerb %+.2f; crush: striker %.2f, struck %.2f m", double(p.roll_contact), double(p.roll_trip), double(p.roll_kerb), double(p.crush_a), double(p.crush_b));
            if (crash_log) log::infof("[cars] crash4: car %u pushed by the cage %.2f m/s (most in a step %.2f), turning %+.2f rad/s", p.key, double(glm::length(p.dv)), double(p.peak), double(p.dw));
        }
    }
    // (round 5: a struck car's tilt after the cage let it go - stepped here until it settles; one that lies on its side or roof stays
    //  so, and a car of the traffic that does is its driver's end of the drive: driverless - it stops, its people get out, the
    //  recovery truck comes for it - npc::World::kill)
    for (auto it = X.tilt.begin(); it != X.tilt.end();) {
        CarTilt& T = it->second;
        bool here = false; int agent = -1;
        for (const JeepState* k : jeep_all_) if (k == it->first) here = true;
        for (const NpcCar& nc : npc_cars_) if (nc.car == it->first) { here = true; agent = nc.agent; }
        if (!here) { it = X.tilt.erase(it); continue; }
        if (T.fed != frame_number_) {
            T.handoff.advance(dt);
            car_tilt::step(T.s, T.c, dt);
        }
        if (T.cage && T.fed != frame_number_ && (T.cage_t += dt) > 0.6f) T.cage.reset();      // (round 7: its own cage lives while it is pushed, and a little after)
        // (ROUND 6: A STRUCK NPC CAR'S TILT GOES OVER THE NETWORK - Event::CarTilt, protocol 61: the machine whose cage struck it
        //  tells it ten times a second until it settles, and once when it comes to lie; the others step it between - car_tilt_net.h)
        if (T.fed != 0 && agent >= 0 && net_ && T.sent > -2.0f && (T.sent >= 0.0f || !car_tilt::settled(T.s))) {      // (round 7: from its first tip on - a car made a body ahead of a touch that never came, or not tipped yet, was told once as settled and never again)
            T.sent = std::max(T.sent, 0.0f) + dt;
            const bool done7 = T.s.lying || (car_tilt::settled(T.s) && T.fed + 30 < frame_number_);      // (round 7: settled only once the cage has let it go - in the LAN run the first frame of the blow, not yet tipped, read as settled and ended the telling)
            if (T.sent >= 0.1f || done7) {
                net::Event e{};
                e.kind = net::Event::CarTilt; e.from = net_->id(); e.to = uint32_t(agent);
                car_tilt_net::pack(T.s, e.a, e.b);
                if (T.s.lying) net_->traffic().touch(agent,frame_clock_s_);
                net_->send_event(e);
                T.sent = done7 ? -2.0f : 0.0f;
            }
        }
        // (ROUND 6: a players' car still tipping - or lying - after its slide stopped: laid on the ground and tipped by its tilt every
        //  frame, so what is drawn AND its boxes for the physics (st.body: the driven car's contacts, shots, people) follow it on to
        //  its side or roof - round 5 left the body as the slide's last frame had it, upright)
        JeepState* pc = nullptr;
        for (JeepState* k : jeep_all_) if (k == it->first) pc = k;
        if (pc && pc != jeep_ && !pc->driving && pc->net_owner == 0 && pc->posed && T.fed + 1 < frame_number_) {
            const auto sh = X.shove.find(pc);
            glm::vec4& g = T.ground;
            if (sh != X.shove.end() && (glm::length(sh->second.v) >= 0.03f || std::abs(sh->second.w) >= 0.03f)) { /* (sliding: the slide lays it and keeps `ground`) */ }
            else {
                if (g.w < -1e8f) {      // (where it stands untipped: the body less its tilt, once - then kept, nothing drifts)
                    const glm::mat4 G0 = pc->st.body * glm::inverse(crash_tilt_m(X.tilt, pc));
                    const glm::vec3 fw = -glm::vec3(G0[2]);
                    g = glm::vec4(glm::vec3(G0[3]), std::atan2(-fw.x, -fw.z));
                }
                pc->body_prev = pc->st.body;
                pc->st.body = car_on_ground(*pc, glm::vec3(g), g.w) * crash_tilt_m(X.tilt, pc);
                for (int w = 0; w < 4; ++w) pc->st.wheel[w] = pc->st.body * glm::translate(glm::mat4(1.0f), pc->wheel_pos[w]);
                pc->st.velocity = pc->st.angular_velocity = glm::vec3(0.0f);
                jeep_place(*pc, pc->st, dt);
            }
        }
        if (T.s.lying && !T.told) {
            T.told = true;
            if (agent >= 0 && agent < npc::kMaxAgents && npc_ && authority) npc_->kill(agent);
            log::infof("[cars] a struck car (%s) lies on its %s", static_cast<const JeepState*>(it->first)->dir.c_str(), std::abs(T.s.roll) > 2.5f ? "roof" : "side");
        }
        if (log4 && t4 >= 0.0f && t4 < 1.5f) log::infof("[crash4]   struck car tilt: pitch %+.1f roll %+.1f deg%s", double(glm::degrees(T.s.pitch)), double(glm::degrees(T.s.roll)), T.s.lying ? " (lying)" : "");
        if (T.handoff.remaining<=0 && car_tilt::settled(T.s) && T.fed + 2 < frame_number_) { it = X.tilt.erase(it); continue; }
        ++it;
    }
    for (size_t a = 0; a < cars.size(); ++a) {
        const Car A = cars[a];
        if (!A.mover) continue;
        const bool a_mine = A.J == jeep_ && sim;
        if (A.agent >= 0 && !authority) continue;                  // (what an NPC car strikes is the host's to say)
        for (size_t b = 0; b < cars.size(); ++b) {
            if (a == b) continue;
            Car& T = cars[b];
            const bool t_npc = T.agent >= 0;
            const bool t_mine = T.J == jeep_ && sim;
            if (race_field && race_field->contains(A.J) && race_field->contains(T.J)) continue;
            // Traffic inside the group already exchanged its impulse and
            // material damage in the shared solve.
            if (soft_pair && !a_mine && !t_mine &&
                physics_->vehicle_in_pair(A.key) && physics_->vehicle_in_pair(T.key)) continue;
            // (2026-12-03: two cars of the traffic strike each other too - the host's to say, each pair once -, and a
            //  traffic car that runs into the simulated one dents both; else as before: an NPC car is struck by this
            //  machine's own car, a standing players' car by whatever moves)
            //  2026-12-09: the race's AI cars - struck by the simulated car (the pair seen once, from its side: it is always
            //  a mover), and by each other (each pair once)
            if (t_npc && A.agent >= 0) { if (T.mover && b < a) continue; }
            else if (A.race && T.race) { if (b < a) continue; }
            else if (t_mine) { if (A.agent < 0) continue; }
            else if (T.race) { if (!a_mine) continue; }
            else if (t_npc ? !a_mine : !T.target) continue;
            if (glm::distance(A.box.c, T.box.c) > 9.0f || std::abs(A.J->st.body[3].y - T.J->st.body[3].y) > 2.5f) continue;
            glm::vec2 n(0.0f);
            const float gap = box_gap(A.box, T.box, n);
            if (gap > 0.14f + glm::length(A.v - T.v) * dt * 2.0f) continue;      // (out of reach this step and the next; the sweep below says whether they meet)
            // (nobody's car: the machine whose car struck it takes it over)
            const bool a_ours = a_mine || A.agent >= 0 || A.J->net_mine || A.race;
            if (!t_npc && !T.J->net_mine && !a_ours) continue;
            auto take_over = [&](CarTrafficState::Shove& S) {
                if (T.J->net_mine || T.race) return;
                T.J->net_mine = true; T.J->net_owner = 0; T.J->net_driven = false; T.J->net_send = 0.0f;
                S.claim = 1.5f;
            };
            // ONE BLOW FOR BOTH (2026-12-03; engine/car_crash.h, tests [crash]): the impulse from the speed the
            // two points of contact close at, the masses and the inertias, friction along the surfaces; the
            // energy gone split by how stiff each car is where it was struck; each car's share as a speed into
            // a wall - which is what its crumple field takes. Swept over two steps (no tunnelling).
            car_crash::Box ba, bt;
            ba.c = A.box.c; ba.ax = A.box.ax; ba.az = A.box.az; ba.hx = A.box.hx; ba.hz = A.box.hz;
            bt.c = T.box.c; bt.ax = T.box.ax; bt.az = T.box.az; bt.hx = T.box.hx; bt.hz = T.box.hz;
            // WHEN: in the step in which they meet, not before (2026-12-03: it was "this step or the next" and at
            // 35 m/s of closing the blow fell with 1.2 m of air between the cars). `time_of_impact` over two steps
            // (nothing passes through); the blow falls once the contact is within this step - within HALF a step
            // for cars that only this code moves (next step they are within the skin, or a hand's breadth in) -,
            // and it is worked out WHERE THEY MEET: both outlines moved on to the moment of contact.
            float toi = 0.0f;
            if (gap > 0.14f) {
                toi = car_crash::time_of_impact(ba, A.v, bt, T.v, dt * 2.0f, 0.14f);      // (the share of the two steps)
                if (toi >= 0.0f) toi *= dt * 2.0f;
                if (toi < 0.0f || toi > ((a_mine || t_mine) ? dt : dt * 0.5f)) continue;
            }
            Car A2 = A, T2 = T;
            if (toi > 0.0f) {
                A2.box.c += A.v * toi; T2.box.c += T.v * toi;
                ba.c = A2.box.c; bt.c = T2.box.c;
                glm::vec2 n2(0.0f);
                box_gap(A2.box, T2.box, n2);
                if (glm::dot(n2, n2) > 0.5f) n = n2;
            }
            auto body_of = [&](const Car& k) {
                car_crash::Body b;
                b.mass = k.mass; b.pos = k.box.c; b.vel = k.v; b.fwd = -k.box.az; b.half_w = k.box.hx; b.half_l = k.box.hz;
                if (k.J == jeep_ && sim) {
                    b.w = k.J->st.angular_velocity.y;
                    if (const float iy = physics_ ? physics_->vehicle_cage_yaw_inertia() : 0.0f; iy > 0.0f) b.inertia = iy;      // (the cage's own, not the plate's: 2026-12-04 round 4)
                }
                else if (k.race) b.w = k.J->st.angular_velocity.y;      // (a race car turns as its own cage does)
                else if (const auto it = X.shove.find(k.J); it != X.shove.end()) b.w = it->second.w;
                if (cdmg_) if (auto* c = cdmg_->car(*k.J, false); c && c->model) b.toughness = c->model->toughness;
                return b;
            };
            const glm::vec2 hit_p = car_crash::contact(ba, bt);
            const car_crash::Result R = car_crash::solve(body_of(A2), body_of(T2), hit_p, n, -1.0f, -1.0f);
            // (two of the traffic: only a real blow - they brush past each other at junctions and in the bays, and that is
            //  the NPC engine's business, not a crash)
            const bool npc_pair = t_npc && A.agent >= 0;
            // (a car of the traffic that backs - a manoeuvre, npc/manoeuvre.h - and touches something has not rammed it:
            //  as between two of the traffic, only a real blow counts; the physics' body still holds the cars apart)
            const float least = (npc_pair || (A.agent >= 0 && A.reversing)) ? 2.5f : 0.6f;
            const bool scrape = !npc_pair && !(A.agent >= 0 && A.reversing) && !(R.hit && R.closing > 0.6f) && gap < 0.06f && std::abs(R.slide) > 2.5f;
            if ((R.hit && R.closing > least) || scrape) {
                const size_t ta = t_npc ? size_t(T.agent) % size_t(npc::kMaxViews) : 0, aa = A.agent >= 0 ? size_t(A.agent) % size_t(npc::kMaxViews) : 0;
                if (t_npc ? X.npc_cool[ta] > 0.0f : (t_mine ? (A.agent >= 0 && X.npc_cool[aa] > 0.0f) : X.shove[T.J].cool > 0.0f)) continue;
                // CRASHES ROUND 4: the driven car's cage in a real crash with a car it can push (of the traffic, or a players'
                // car that stands) - that car becomes a body of finite mass in the cage's solve for 1.2 s (lengthened by
                // every blow after), and the blow is NOT dealt here in one frame: the cage's contact pushes both over the
                // crush (the pushes are handed over above). The damage below still goes by this solve's energy.
                bool paired = soft_pair && (a_mine || t_mine) && physics_->vehicle_in_pair(a_mine ? T.key : A.key);
                bool dyn = paired;
                if (!paired && !scrape && (a_mine || t_mine) && physics_->vehicle_is_cage() && R.closing >= crumple::kDynamicClosing) {
                    const Car& O = a_mine ? T : A;
                    if (O.agent >= 0 || (!O.race && O.J != jeep_ && !O.J->driving && (O.J->net_mine || O.J->net_owner == 0))) {
                        float hx, z0, z1; O.J->body_box(hx, z0, z1);
                        const glm::vec3 com(O.B * glm::vec4(0.0f, O.J->tune.com_height, 0.5f * (z0 + z1), 1.0f));
                        float w0 = 0.0f;
                        if (const auto it = X.shove.find(O.J); it != X.shove.end()) w0 = it->second.w;
                        paired = activate_pair(O,w0);
                        dyn = paired || physics_->vehicle_car_crash(O.key, O.mass, car_crash::plate_inertia(O.mass, O.box.hx, O.box.hz), com, glm::vec3(O.v.x, 0.0f, O.v.y), w0, O.B, 1.2f, O.box.hx, O.box.hz,
                                                             // (it gives as far as its drawn dent: the share of crush_depth the damage deals for its part of the energy - drawn = real
                                                             // (round 5: and at least 0.3 m - its bumper, foam and crash beam: with the dent alone, 0.1 m at 60 km/h, the contact went rigid in the
                                                             //  first frame - 22 g at 60, 34 g at 90 in the game)
                                                             0.0f, O.J->tune.com_height);      // (round 6: 0 - its crumple zone by its size, engine/crumple.h; its drawn dent follows the crush - the dent top-up after the pushes)
                        if (dyn) { CarTilt& T6 = X.tilt[O.J]; T6.dent = std::max(T6.dent, car_damage::kDentShare * car_deform::crush_depth(a_mine ? R.ebs_b : R.ebs_a, [&] { if (cdmg_) if (auto* dc = cdmg_->car(*O.J, false); dc && dc->model) return dc->model->toughness; return 1.0f; }()));
                                   T6.dent_me = std::max(T6.dent_me, car_damage::kDentShare * car_deform::crush_depth(a_mine ? R.ebs_a : R.ebs_b, 1.0f)); }      // (what the blow's damage draws: the dents the top-up adds to)
                    }
                }
                if (log4 && (a_mine || t_mine) && !scrape && t4 < 0.0f) {
                    t4 = 0.0f; v4 = glm::length(glm::vec2(me.st.velocity.x, me.st.velocity.z));
                    o4 = a_mine ? T.J : A.J; o4p = glm::vec3(o4->st.body[3]); me4 = glm::vec3(me.st.body[3]);
                    log::infof("[crash4] the blow: closing %.1f m/s, %s (%.0f kg on %.0f kg)%s", double(R.closing), car_crash::kind_name(R.kind), double(A.mass), double(T.mass), dyn ? " - over the crush, the other a body of finite mass" : " - one blow (as before)");
                }
                const float cool = scrape ? 0.12f : 0.3f;
                const glm::vec2 dv = (scrape || dyn) ? glm::vec2(0.0f) : R.dv_b, dva = (scrape || dyn) ? glm::vec2(0.0f) : R.dv_a;
                const float spin = (scrape || dyn) ? 0.0f : std::clamp(R.dw_b, -2.5f, 2.5f), spin_a = (scrape || dyn) ? 0.0f : std::clamp(R.dw_a, -2.5f, 2.5f);
                // (an NPC car's blow goes to the NPC engine - whose yaw turns the other way round -: by the host
                //  directly, by a client as Event::NpcCarPush)
                auto push_npc = [&](int agent, glm::vec2 d, float w) {
                    if (authority) { if (npc_) npc_->push_car(agent, glm::vec3(d.x, 0.0f, d.y), -w); }
                    else if (net_) {
                        net::Event e{};
                        e.kind = net::Event::NpcCarPush; e.from = net_->id(); e.to = uint32_t(agent);
                        e.a[0] = d.x; e.a[2] = d.y; e.b[0] = -w;
                        net_->send_event(e);
                    }
                };
                const glm::vec3 p3(hit_p.x, 0.5f * (A.J->st.body[3].y + T.J->st.body[3].y) + 0.6f, hit_p.y), n3(n.x, 0.0f, n.y);
                const glm::vec3 imp_t = n3 * R.jn + glm::vec3(R.tangent.x, 0.0f, R.tangent.y) * R.jt;      // (on the struck car; minus it on the striker)
                if (t_npc) { X.npc_cool[ta] = cool; if (!scrape && !dyn) push_npc(T.agent, dv, spin); }
                else if (T.race) { X.shove[T.J].cool = cool - 0.05f; if (!scrape) race_car_impulse(*T.J, imp_t, p3, true); }
                else if (!t_mine) {
                    CarTrafficState::Shove& S = X.shove[T.J];
                    take_over(S);
                    S.v += dv; S.w = std::clamp(S.w + spin, -2.5f, 2.5f); S.cool = cool - 0.05f;
                    if (!scrape) S.loose = npc::car_slide::rule().loose_time;      // (round 4, dyn: its speed comes from the cage frame by frame)      // (its handbrake does not hold against a blow: it rolls a moment)
                    T.v = S.v;
                }
                // (the striker: an NPC car slows and turns by its own share - it was not touched before; a car that
                //  slides after a blow likewise; a race car by its own cage. The simulated car: below, at the place it struck)
                if (A.agent >= 0) { X.npc_cool[aa] = cool; if (!scrape && !dyn) push_npc(A.agent, dva, spin_a); }
                else if (A.race) { if (!scrape) race_car_impulse(*A.J, -imp_t, p3, true); }
                else if (!a_mine && !scrape) if (const auto it = X.shove.find(A.J); it != X.shove.end()) { it->second.v += dva; it->second.w = std::clamp(it->second.w + spin_a, -2.5f, 2.5f); }
                ++X.strikes;
                // (THE DAMAGE, car_damage.cpp: both cars at the point of contact, each by ITS share of the energy as
                //  a speed into a wall; a side-swipe hands on the sliding speed - a long shallow scrape as the
                //  point moves along the flank. NPC cars: car_npc_impact tells the other machines the blow.)
                const float slide = (scrape || R.kind == car_crash::SideSwipe) ? std::abs(R.slide) : 0.0f;
                if (cdmg_ && paired) cdmg_->struck_t = 0.3f;
                if (cdmg_ && !paired) {
                    cdmg_->struck_t = 0.3f;      // (this blow is dealt here: car_damage_tick does not deal the driven car's loss of speed again)
                    // (an NPC car's blow where it is DRAWN: the point found on its true outline - round 3, above - taken to its model)
                    auto drawn = [](const Car& k, glm::vec3 q, bool dir) { const glm::mat4 M = k.J->st.body * glm::inverse(k.B); return glm::vec3(M * glm::vec4(q, dir ? 0.0f : 1.0f)); };
                    const glm::vec3 pT = drawn(T, p3, false), nT = drawn(T, n3, true), pA = drawn(A, p3, false), nA = drawn(A, n3, true);
                    // (ROUND 8: in a crash over the crush (dyn) the DRIVEN car's dent is its cage's real crush (cage_car crush_and_hold) - its blow here only
                    //  marks and scratches it, 4 m/s at most: the energy's dent on top pulled its nose in a second time, ahead of the crush)
                    const float ebs_me_a = (dyn && A.J == jeep_) ? 0.0f : R.ebs_a, ebs_me_b = (dyn && T.J == jeep_) ? 0.0f : R.ebs_b;      // (round 9: none at all - even a 4 m/s blow set its cage to be morphed, and while that was pending its crush was not read: drawn 0.2 - 0.4 m behind the physics)
                    if (t_npc) { if (R.ebs_b >= 1.0f) car_npc_impact(T.agent, pT, -nT, R.ebs_b, true); else if (slide > 0.0f) cdmg_->hit(*T.J, pT, -nT, 0.0f, slide, "was scraped"); }
                    else if (t_mine || T.J->net_mine || T.race) { if (cdmg_->hit(*T.J, p3, -n3, ebs_me_b, slide, "was struck")) if (auto* tc = cdmg_->car(*T.J, false)) tc->placed_dirty = true; }
                    if (A.agent >= 0) { if (R.ebs_a >= 1.0f) car_npc_impact(A.agent, pA, nA, R.ebs_a, true); else if (slide > 0.0f) cdmg_->hit(*A.J, pA, nA, 0.0f, slide, "scraped a car"); }
                    else if (a_ours) cdmg_->hit(*A.J, p3, n3, ebs_me_a, slide, "struck a car");
                }
                // (the simulated car gives up its share where it struck - the struck car is moved away by this blow
                //  at once, and the physics' own contact then only sees what is left of it)
                if (a_mine && !scrape && !dyn) {
                    const glm::vec3 imp = -(n3 * R.jn + glm::vec3(R.tangent.x, 0.0f, R.tangent.y) * R.jt);
                    if (physics_->vehicle_is_cage()) physics_->vehicle_local_impulse(imp, p3, 1.4f);
                    else physics_->vehicle_impulse(imp * 0.6f, glm::vec3(p3.x, A.J->st.body[3].y + A.J->tune.com_height, p3.z));      // (the rigid car: its contact with the body takes the rest)
                }
                // (2026-12-03: and the simulated car STRUCK by a car of the traffic takes its share the same way - it
                //  was dented and stood where it was until the physics' body shouldered it aside)
                if (t_mine && !scrape && !dyn) {
                    const glm::vec3 imp = n3 * R.jn + glm::vec3(R.tangent.x, 0.0f, R.tangent.y) * R.jt;
                    if (physics_->vehicle_is_cage()) physics_->vehicle_local_impulse(imp, p3, 1.4f);
                    else physics_->vehicle_impulse(imp * 0.6f, glm::vec3(p3.x, T.J->st.body[3].y + T.J->tune.com_height, p3.z));
                }
                // (a real crash: hazard lights on both, and the security centre is told - npc/security.h)
                const float worst = std::max(R.ebs_a, R.ebs_b);
                if (!scrape && worst > 3.0f) { car_lamps_hazard(*A.J, 12.0f); car_lamps_hazard(*T.J, 12.0f); }
                if (!scrape && worst > 5.0f && authority) security_report(3 /* CarWreck */, p3, std::clamp(worst / 16.0f, 0.2f, 1.0f), 6.0f);
                if (lg || crash_log) log::infof("[cars] %s%s %s %s%s: %s, closing %.1f m/s (restitution %.2f), sliding %.1f (gap %.2f m); impulse %.0f + %.0f N s; it goes off at %.1f m/s turning %.2f rad/s, the striker loses %.1f m/s; %.0f kJ gone: as into a wall at %.0f km/h and %.0f km/h",
                                   A.J->dir.c_str(), a_mine ? " (simulated here)" : A.agent >= 0 ? " (NPC)" : "", glm::dot(A.v, A.v) < glm::dot(T.v, T.v) * 0.25f ? "was struck by" : "struck", T.J->dir.c_str(), t_npc ? " (NPC)" : t_mine ? " (simulated here)" : "", scrape ? "a scrape" : car_crash::kind_name(R.kind),
                                   double(R.closing), double(R.restitution), double(R.slide), double(gap), double(R.jn), double(R.jt), double(glm::length(dv)), double(spin), double(glm::length(dva)), double(R.energy * 0.001f), double(R.ebs_a * 3.6f), double(R.ebs_b * 3.6f));
            }
            else if (a_mine && gap < 0.10f && me.driving && me.throttle_in > 0.2f && !(t_npc && (!authority || !npc_))) {
                // LEANING ON IT UNDER POWER (2026-12-09, the owner: "the player must be able to push other cars better"):
                // the drive force moves both cars - the pair speeds up by it over both masses (npc/car_slide.h push_accel),
                // the pushed car's brakes let go while it is pushed. Every kind of car: a players' car that stands, a car
                // of the traffic or a commuter's (the host's NPC engine), a race car (its own cage). Before: a players'
                // car only, at 9 m/s2 up to 1.8 m/s whatever the masses, and the NPC and race cars were walls.
                glm::vec3 f = -glm::vec3(me.st.body[2]);
                if (me.st.gear < 0) f = -f;
                if (glm::dot(glm::vec2(f.x, f.z), n) < 0.5f) continue;
                const float acc = npc::car_slide::push_accel(me.throttle_in, A.mass, T.mass);
                const float cap = std::max(glm::dot(A.v, n), 0.0f) + 1.0f;      // (it is pushed, not thrown: never more than a step ahead of the pusher)
                if (glm::dot(T.v, n) >= cap) continue;
                if (t_npc) npc_->push_car(T.agent, glm::vec3(n.x, 0.0f, n.y) * (acc * dt), 0.0f);
                else if (T.race) race_car_impulse(*T.J, glm::vec3(n.x, 0.0f, n.y) * (T.mass * acc * dt), glm::vec3(T.J->st.body * glm::vec4(0.0f, T.J->tune.com_height, 0.0f, 1.0f)), false);
                else {
                    CarTrafficState::Shove& S = X.shove[T.J];
                    take_over(S);
                    S.v += n * (acc * dt); S.loose = npc::car_slide::rule().loose_time;
                    T.v = S.v;
                }
                if (lg && frame_number_ % 30 == 0) log::infof("[cars] %s leans on %s%s (%.0f kg on %.0f kg): %.2f m/s2, it moves at %.2f m/s", A.J->dir.c_str(), T.J->dir.c_str(), t_npc ? " (NPC)" : T.race ? " (race)" : "", double(A.mass), double(T.mass), double(acc), double(glm::dot(T.v, n)));
            }
        }
    }

    // ---- 3. the struck cars slide, less and less
    for (auto it = X.shove.begin(); it != X.shove.end();) {
        CarTrafficState::Shove& S = it->second;
        JeepState* c = nullptr;
        for (JeepState* k : jeep_all_) if (k == it->first) c = k;
        if (c) if (const auto tf = X.tilt.find(c); tf != X.tilt.end() && tf->second.fed == frame_number_) { ++it; continue; }      // (round 8: the cage has it this frame and it is drawn where the cage has it - above; sliding it on too put it a frame ahead, into the striker's drawn nose: 0.47 m)
        const float sp = glm::length(S.v);
        const bool simulated = c && c == jeep_ && c->spawned;
        if (!c || simulated || c->driving || c->net_owner != 0 || (sp < 0.03f && std::abs(S.w) < 0.03f)) {
            S.v = glm::vec2(0.0f); S.w = 0.0f;
            if (c && !simulated && c->net_owner == 0 && c->posed) {    // (at rest: no speed, and drawn where it stands)
                c->st.velocity = c->st.angular_velocity = glm::vec3(0.0f);
                c->body_prev = c->st.body;
                jeep_place(*c, c->st, dt);
            }
            if (S.claim <= 0.0f && S.cool <= 0.0f) { it = X.shove.erase(it); continue; }
            ++it;
            continue;
        }
        const PhysicsWorld::VehicleState prev = c->st;
        // (ROUND 6: a tipped car slides from where it STANDS - its untipped place, CarTilt::ground -, not from its tipped body's origin:
        //  that moved by the tilt's pivot every frame and a car rolling over ran off at 100 m/s, round 6's first side run)
        const auto tip6 = X.tilt.find(c);
        const bool tipped6 = tip6 != X.tilt.end() && tip6->second.ground.w > -1e8f;
        const glm::vec3 p0 = tipped6 ? glm::vec3(tip6->second.ground) : glm::vec3(prev.body[3]);
        glm::vec3 p1 = p0 + glm::vec3(S.v.x, 0.0f, S.v.y) * dt;
        // (not through a wall, a tree or a rock: it stops there)
        bool blocked = false;
        {
            float hx, z0, z1; c->body_box(hx, z0, z1);
            const glm::vec3 mid = glm::vec3(prev.body * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f)) + (p1 - p0) + glm::vec3(S.v.x, 0.0f, S.v.y) * (0.9f / std::max(sp, 0.1f));
            auto in = [&](const collision::AABB& a) {
                if (a.max.y < p0.y + 0.45f || a.min.y > p0.y + 1.6f) return false;
                if (a.max.x - a.min.x > 800.0f || a.max.z - a.min.z > 800.0f) return false;
                return mid.x > a.min.x - 0.9f && mid.x < a.max.x + 0.9f && mid.z > a.min.z - 0.9f && mid.z < a.max.z + 0.9f;
            };
            for (const auto& a : wv_cols_) if (in(a)) { blocked = true; break; }
            if (!blocked) for (const auto& a : world_.aabbs) if (in(a)) { blocked = true; break; }
            if (!blocked) for (const auto& a : pkg_colliders()) if (in(a)) { blocked = true; break; }
        }
        // (NO GHOSTING, the 2026-12-10 review: nor into another vehicle - the one space's guard, as an NPC car's knock is
        //  held by it (npc_step.cpp). On its tyres it slides three times as far as it did, and only walls were looked
        //  for: it could come to rest inside the cars of a queue. Out of the car that struck it, it may move - the
        //  guard's own rule. People on foot are car_hits.cpp's, as before.)
        if (!blocked) if (npc::VehicleSpace* VS = vspace_ptr()) {
            size_t ci = 0;
            while (ci < jeep_all_.size() && jeep_all_[ci] != c) ++ci;
            float hx, z0, z1; c->body_box(hx, z0, z1);
            const glm::vec3 cc = glm::vec3(prev.body * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f)) + (p1 - p0);
            const glm::vec3 fw = -glm::vec3(prev.body[2]);
            const npc::VBox to = npc::vs_box(npc::vs_key(npc::VSys::Player, uint32_t(ci)), cc, std::atan2(fw.x, -fw.z), 0.5f * (z1 - z0), hx, 0.0f, npc::kVsPhysical);
            if (std::isfinite(cc.x + cc.z) && !VS->may_move(to, nullptr, [](const npc::VBox& o) {
                    // (only what is a vehicle stops it: no person, no hole in the road, no cone, no red light's bar)
                    const npc::VSys s = npc::vs_sys(o.key);
                    const bool vehicle = s == npc::VSys::Traffic || s == npc::VSys::Commute || s == npc::VSys::Medic || s == npc::VSys::Quarry || s == npc::VSys::Player ||
                                         s == npc::VSys::Aircraft || (s == npc::VSys::Works && npc::vs_index(o.key) < 1000u);
                    return !vehicle || (o.flags & npc::kVsPerson) != 0;
                })) blocked = true;
        }
        if (blocked) { S.v = glm::vec2(0.0f); S.w = 0.0f; p1 = p0; }
        p1.y += surface(p1.x, p1.z) - surface(p0.x, p0.z);
        const glm::mat4 M = glm::translate(glm::mat4(1.0f), p1) * glm::rotate(glm::mat4(1.0f), S.w * dt, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::translate(glm::mat4(1.0f), -p0);
        c->st.body = M * prev.body;
        for (int w = 0; w < 4; ++w) c->st.wheel[w] = M * prev.wheel[w];
        {   // (on its four wheels where it has slid to: 2026-11-27 - it kept the tilt and the height of where
            //  it was struck, and over a dip or a rise it hung in the air or sank in)
            const glm::vec3 fw = -glm::vec3(c->st.body[2]);
            const float yaw6 = tipped6 ? tip6->second.ground.w + S.w * dt : std::atan2(-fw.x, -fw.z);
            c->st.body = car_on_ground(*c, p1, yaw6) * crash_tilt_m(X.tilt, c);      // (round 5: and tipped as struck)
            if (tip6 != X.tilt.end()) tip6->second.ground = glm::vec4(p1, yaw6);      // (round 6: where it stands, untipped)
            for (int w = 0; w < 4; ++w) c->st.wheel[w] = c->st.body * glm::translate(glm::mat4(1.0f), c->wheel_pos[w]);
        }
        c->st.velocity = glm::vec3(S.v.x, 0.0f, S.v.y);
        c->st.angular_velocity = glm::vec3(0.0f, S.w, 0.0f);
        c->body_prev = prev.body;
        jeep_place(*c, prev, dt);
        const float left = glm::length(S.v);
        {   // (2026-12-09: on its tyres - it rolls along its axis while its brakes are let go, scrubs across it; it lost
            //  6 m/s every second whichever way before, as on four locked wheels: npc/car_slide.h)
            const glm::vec3 fw = -glm::vec3(c->st.body[2]);
            npc::car_slide::step(S.v, S.w, glm::vec2(fw.x, fw.z), S.loose, dt);
        }
        if (lg && frame_number_ % 30 == 0) log::infof("[cars] %s slides: at (%.1f, %.2f, %.1f), %.1f m/s", c->dir.c_str(), p1.x, p1.y, p1.z, double(left));
        ++it;
    }
    if (lg && sim && frame_number_ % 60 == 0)
        log::infof("[cars] the simulated car: %.1f m/s at (%.1f, %.1f); %zu cars with an outline here, %d blows dealt so far", double(glm::length(me.st.velocity)), at.x, at.z, cars.size(), X.strikes);
}

// (the host's) a client's car struck an NPC car.
void VulkanEngine::npc_car_push(const net::Event& e) {
    if (!npc_ || npc_->replica() || e.to >= uint32_t(npc::kMaxViews)) return;
    if (e.to >= npc::kMaxAgents && ((e.to-npc::kMaxAgents)&1u)) return; // the commuter, not the car
    glm::vec3 dv(e.a[0], 0.0f, e.a[2]);
    if (!std::isfinite(dv.x + dv.z + e.b[0])) return;
    const float l = glm::length(dv);
    if (l > 30.0f) dv *= 30.0f / l;
    npc_->push_car(int(e.to), dv, std::clamp(e.b[0], -2.5f, 2.5f),e.v==1.f);
}

// The players' cars on or by the road, for the NPC engine's traffic (the machine that steps it).
void VulkanEngine::npc_feed_obstacles() {
    if (!npc_ || npc_->replica()) return;
    static const bool off = std::getenv("VIBE_NPC_NO_OBSTACLES") != nullptr;
    std::vector<npc::Obstacle> obs;
    for (size_t i = 0; !off && i < jeep_all_.size(); ++i) {
        const JeepState& J = *jeep_all_[i];
        if (!J.loaded || !J.posed) continue;
        float hx, z0, z1; J.body_box(hx, z0, z1);
        const glm::vec3 c(J.st.body * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f));
        if (highway::distance(c.x, c.z) > 20.0f) continue;
        npc::Obstacle o;
        o.id = uint32_t(i) + 1u; o.pos = c;
        const glm::vec3 f = -glm::vec3(J.st.body[2]);
        o.yaw = std::atan2(f.x, -f.z);
        const bool moves = (&J == jeep_ && J.spawned) || J.net_owner != 0 || (cars_x_ && cars_x_->shove.count(&J));
        if (moves && std::isfinite(J.st.velocity.x + J.st.velocity.z)) o.vel = J.st.velocity;
        o.half_w = hx; o.half_l = 0.5f * (z1 - z0);
        obs.push_back(o);
    }
    // (and a body lying on the road: the traffic stops for it and goes round it - npc.cpp "A JAM")
    for (size_t k = 0; !off && physics_ && k < corpses_.size(); ++k) {
        const Corpse& c = corpses_[k];
        if (!c.rag) continue;
        glm::vec3 p = c.p0[0]; glm::quat q = c.q0[0];
        physics_->ragdoll_part(c.rag, 0, p, q);
        if (highway::distance(p.x, p.z) > 8.0f) continue;
        npc::Obstacle o;
        o.id = 50000u + uint32_t(k); o.pos = p;
        o.half_w = 0.6f; o.half_l = 1.0f;
        obs.push_back(o);
    }
    if (!off) medic_obstacles(obs);        // (and the ambulances: the traffic keeps behind them, goes round one that stands - medic_world.cpp)
    if (!off) quarry_obstacles(obs);       // (and the quarry's lorries: quarry.cpp)
    if (!off) works_obstacles(obs);        // (and the road works' vehicles and cones: works_world.cpp)
    if (!off) hazard_obstacles(obs);       // (and the holes bombs left in the road: security_world.cpp, npc/hazard.h)
    story_obstacles(obs);                  // (and a story scene's bus on rails: story/story.cpp)
    signals_obstacles(obs);                // (and the bars of the red traffic lights: signals.cpp)
    npc_->set_obstacles(obs);
}

// =======================================================================================
// THE POLICE (until 2026-12-10 "the military police", in olive drab). Two of the NPC engine's cars are the police's
// (npc.cpp make_driver), and the hunt adds more: drawn with the police car's model (assets/police: white, a yellow-and-
// navy check band, POLICE - tools/police/make_police.py) with a light bar on the roof. They patrol with the traffic; now and
// then the siren goes on - then they drive fast, the bar flashes blue and red, and the others
// make way (all of that is the NPC engine's: View::style says which car is the police's and
// whether its siren is on, on every machine).
//   the bar    three small parts made here (a base and two lamps), drawn on the roof of the
//              model lent to a police car; the lamps are lit in turn while the siren is on
//              and throw a glow (jeep_fx);
//   the siren  engine/siren_synth.h makes the sound - wail and yelp, no recording - and
//              siren_audio_tick plays it from the car.
// Hooks: VIBE_LOG_TRAFFIC=1 (who pulls out to pass, who is back, sirens on and off, what is
// heard: each siren's distance and gain every half second), VIBE_TEST_SIREN=1 (every siren on;
// =stay: and the eye is put beside one and stays - with VIBE_TEST_HOLD), VIBE_NO_SIREN=1 (no sound), VIBE_SIREN_GAIN=<x>,
// VIBE_NPC_CAM=police / passing (the eye goes with a police car / a car that is passing).
namespace {
// The bar's three boxes in its own frame (the roof's middle at 0): middle and half size.
const glm::vec3 kBarC[3] = { { 0.0f, 0.03f, 0.0f }, { -0.30f, 0.10f, 0.0f }, { 0.30f, 0.10f, 0.0f } };
const glm::vec3 kBarH[3] = { { 0.58f, 0.03f, 0.15f }, { 0.24f, 0.05f, 0.12f }, { 0.24f, 0.05f, 0.12f } };
const glm::vec3 kBarLamp[2] = { { 0.05f, 0.16f, 1.0f }, { 1.0f, 0.05f, 0.04f } };      // blue on the left, red on the right
}

void VulkanEngine::police_init() {
    if (!cars_x_ || npc_cars_.empty()) return;
    std::vector<CastleMeshGpu> made;
    for (int p = 0; p < 3; ++p) {
        game::LevelMesh lm;
        for (int k = 0; k < 3; ++k)
            for (int s = -1; s <= 1; s += 2) {
                glm::vec3 n(0.0f), u(0.0f), v(0.0f);
                n[k] = float(s); u[(k + 1) % 3] = 1.0f; v[(k + 2) % 3] = 1.0f;
                const float hu = kBarH[p][(k + 1) % 3], hv = kBarH[p][(k + 2) % 3];
                const glm::vec3 o = kBarC[p] + n * kBarH[p][k];
                glm::vec3 a = o - u * hu - v * hv, b = o + u * hu - v * hv, c = o + u * hu + v * hv, d = o - u * hu + v * hv;
                if (glm::dot(glm::cross(b - a, d - a), n) < 0.0f) std::swap(b, d);
                const uint32_t i0 = uint32_t(lm.verts.size());
                lm.verts.push_back({ a, n, 0.0f, 0.0f }); lm.verts.push_back({ b, n, 1.0f, 0.0f });
                lm.verts.push_back({ c, n, 1.0f, 1.0f }); lm.verts.push_back({ d, n, 0.0f, 1.0f });
                lm.idx.insert(lm.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 });
            }
        lm.tex_albedo = lm.tex_normal = -1;
        lm.tint = lm.fallback = p == 0 ? glm::vec3(0.03f, 0.03f, 0.035f) : kBarLamp[p - 1] * 0.45f;
        if (p > 0) { lm.emissive = kBarLamp[p - 1]; lm.full_emissive = true; }
        lm.relief = 0.0f;
        lm.bmin = kBarC[p] - kBarH[p]; lm.bmax = kBarC[p] + kBarH[p];
        made.push_back(make_mesh_part(lm));
    }
    build_mesh_part_blas(made);
    for (auto& g : made) jeep_owned_.push_back(g);
    const glm::mat4 away = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -20000.0f, 0.0f));
    for (int k = 0; k < 2 + npc::Medic::kFleet + 4; ++k) {   // (the two police cars' and the ambulances': npc/medic.h; 4 for the players' ambulances: car_work_tick)
        CarTrafficState::Bar b;
        b.first = jeep_draw_.size();
        for (int p = 0; p < 3; ++p) {
            CastleMeshGpu g = made[size_t(p)];
            g.xf = g.xf_prev = away; g.bmin = g.bmax = glm::vec3(0.0f, -20000.0f, 0.0f); g.emissive = glm::vec4(0.0f);
            jeep_draw_.push_back(g);
        }
        cars_x_->bars.push_back(b);
    }
}

void VulkanEngine::police_place(float dt) {
    if (!cars_x_) return;
    CarTrafficState& X = *cars_x_;
    X.flash_t += dt;
    static const bool lg = std::getenv("VIBE_LOG_TRAFFIC") != nullptr;
    // (the log: what changed about a car since the last frame)
    for (size_t i = 0; i < npc_views_.size() && i < 100; ++i) {
        const npc::View& v = npc_views_[i];
        const uint8_t st = v.kind == npc::Kind::Car && !v.hidden ? v.style : uint8_t(0);
        const uint8_t ch = uint8_t(st ^ X.style_was[i]);
        if (lg && ch) {
            if (ch & npc::kCarOvertaking) log::infof("[traffic] car %d %s at (%.0f, %.0f), %.1f m/s%s", int(i), (st & npc::kCarOvertaking) ? "pulls out to pass" : "is back in its lane", v.pos.x, v.pos.z, double(v.speed), (st & npc::kCarPolice) ? " (police)" : "");
            if (ch & npc::kCarSiren) log::infof("[traffic] police car %d: siren %s at (%.0f, %.0f), %.0f m from the eye", int(i), (st & npc::kCarSiren) ? "ON" : "off", v.pos.x, v.pos.z, double(glm::distance(v.pos, player_.eye_position())));
        }
        X.style_was[i] = st;
    }
    if (lg && npc_ && !npc_->replica() && frame_number_ % 600 == 0) {
        const npc::World::Traffic t = npc_->traffic();
        log::infof("[traffic] on the road: %d slow, %d speeders, %d police (%d with the siren on), %d passing now; overtakes so far %d, given up %d; the fastest drives %.1f m/s",
                   t.slow, t.speeders, t.police, t.sirens, t.overtaking, t.overtakes, t.given_up, double(t.fastest));
        // (what stands on the road for the traffic, and who is held up by it: npc.cpp "A JAM")
        std::istringstream ds(npc_->describe_road());
        for (std::string ln; std::getline(ds, ln);) log::infof("[traffic]   %s", ln.c_str());
    }
    // ---- the light bars: one on each police car that is shown
    const glm::mat4 away = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -20000.0f, 0.0f));
    std::vector<int> was;
    for (CarTrafficState::Bar& b : X.bars) { was.push_back(b.agent); b.agent = -1; b.lit[0] = b.lit[1] = false; }
    size_t k = 0;
    for (const NpcCar& nc : npc_cars_) {
        if (k >= X.bars.size()) break;
        if (nc.agent < 0 || !nc.car->posed || size_t(nc.agent) >= npc_views_.size()) continue;
        const npc::View& v = npc_views_[size_t(nc.agent)];
        if (v.kind != npc::Kind::Car || v.hidden || !(v.style & (npc::kCarPolice | npc::kCarAmbulance))) continue;      // (and the ambulances': npc/medic.h)
        const JeepState& J = *nc.car;
        CarTrafficState::Bar& b = X.bars[k];
        b.agent = nc.agent; b.siren = (v.style & (npc::kCarSiren | npc::kCarLights)) != 0;      /* (kCarLights: at a scene, the bar flashes and the siren is silent) */ b.blue = (v.style & npc::kCarAmbulance) != 0;
        float top = 0.0f;
        for (size_t i = 0; i < J.n_body && i < J.local.size(); ++i) top = std::max(top, J.local[i].second.y);
        // The whip aerials extend above the roof skin on both reserve cars.
        if (J.dir==npc::kMilitaryDir) top=1.73f;
        if (J.dir==npc::kArmourDir) top=2.30f;
        const glm::mat4 on_roof = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, top - 0.012f, J.seat.z + 0.12f));
        const glm::mat4 M = J.st.body * on_roof, Mp = was[k] == nc.agent ? J.body_prev * on_roof : M;
        // (the siren on: the two lamps in turn, each a double flash)
        if (b.siren) {
            const float ph = X.flash_t * 1.7f - std::floor(X.flash_t * 1.7f);
            const float sub = ph * 8.0f - std::floor(ph * 8.0f);
            b.lit[0] = ph < 0.5f && sub < 0.62f;
            b.lit[1] = ph >= 0.5f && sub < 0.62f;
        }
        for (int p = 0; p < 3; ++p) {
            CastleMeshGpu& g = jeep_draw_[b.first + size_t(p)];
            g.xf_prev = Mp; g.xf = M;
            world_aabb_of_box(M * glm::translate(glm::mat4(1.0f), kBarC[p]), kBarH[p], g.bmin, g.bmax);
            if (p > 0) g.emissive = b.lit[p - 1] ? glm::vec4(kBarLamp[b.blue ? 0 : p - 1] * 9.0f, 2.0f) : glm::vec4(0.0f);
        }
        for (int s = 0; s < 2; ++s) b.lamp[s] = glm::vec3(M * glm::vec4(kBarC[s + 1] + glm::vec3(0.0f, 0.06f, 0.0f), 1.0f));
        ++k;
    }
    // (the players' ambulances with the siren on - their driver's G: car_work_tick - flash blue the same way)
    for (size_t pi = 0; pi < jeep_all_.size() && k < X.bars.size(); ++pi) {
        const JeepState& J = *jeep_all_[pi];
        if (!J.posed || !J.siren || dir_kind(J.dir) != npc::kAmbulance) continue;
        CarTrafficState::Bar& b = X.bars[k];
        b.agent = 100000 + int(pi); b.siren = true; b.blue = true;
        float top = 0.0f;
        for (size_t i = 0; i < J.n_body && i < J.local.size(); ++i) top = std::max(top, J.local[i].second.y);
        const glm::mat4 on_roof = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, top - 0.012f, J.seat.z + 0.12f));
        const glm::mat4 M = J.st.body * on_roof, Mp = was[k] == b.agent ? J.body_prev * on_roof : M;
        const float ph = X.flash_t * 1.7f - std::floor(X.flash_t * 1.7f);
        const float sub = ph * 8.0f - std::floor(ph * 8.0f);
        b.lit[0] = ph < 0.5f && sub < 0.62f;
        b.lit[1] = ph >= 0.5f && sub < 0.62f;
        for (int p = 0; p < 3; ++p) {
            CastleMeshGpu& g = jeep_draw_[b.first + size_t(p)];
            g.xf_prev = Mp; g.xf = M;
            world_aabb_of_box(M * glm::translate(glm::mat4(1.0f), kBarC[p]), kBarH[p], g.bmin, g.bmax);
            if (p > 0) g.emissive = b.lit[p - 1] ? glm::vec4(kBarLamp[0] * 9.0f, 2.0f) : glm::vec4(0.0f);
        }
        for (int s = 0; s < 2; ++s) b.lamp[s] = glm::vec3(M * glm::vec4(kBarC[s + 1] + glm::vec3(0.0f, 0.06f, 0.0f), 1.0f));
        ++k;
    }
    for (size_t i = k; i < X.bars.size(); ++i)
        for (int p = 0; p < 3; ++p) {
            CastleMeshGpu& g = jeep_draw_[X.bars[i].first + size_t(p)];
            g.xf = g.xf_prev = away; g.bmin = g.bmax = glm::vec3(0.0f, -20000.0f, 0.0f); g.emissive = glm::vec4(0.0f);
        }
}

// THE SIREN'S SOUND: a source of the one spatialiser (audio.h "A SOURCE": source_start /
// source_update / source_stop), as the engines are - the distance law down to silence, the
// air's low-pass, Doppler, the side it is on, a hill in the way, the echo, the cabin. This
// function only says where each siren is, how fast it moves and how loud it is beside it.
//   whose: every police car of the NPC engine whose siren is on (View::style, the same on
//     every machine), BY ITS AGENT NUMBER and from the NPC world's own place and speed -
//     whether a car model is lent to it or not (only the nearest 15 cars within 700 m are
//     drawn; a siren carries a kilometre: sound_space::kSirenShape).
//   starts: when it comes within hearing (the gain is 0 there: out of silence) or is switched
//     on (the spatialiser brings it up in a tenth of a second).
//   stops: switched off, the car taken or gone - source_stop fades it where it was and frees
//     it; driven out of hearing - it has faded to nothing by the distance law before that.
// The clips (engine/siren_synth.h, 16 s: the police's wail and yelp, the ambulance's two-tone hi-lo) loop;
// each car begins at another place in its clip. Tracked files: assets/sounds/siren_police.wav, siren_ambulance.wav.
// (Before 2026-11-25 this was a tracked voice a roof-bar slot with its own law - half at 40 m,
// by the square of the distance: 41 dB down at 300 m - that only sounded while the car was
// drawn and changed car when the bars were dealt out anew.)
// Called from car_audio_tick, every frame.
void VulkanEngine::siren_audio_tick(float dt) {
    if (!cars_x_ || !audio_ || !audio_->ok() || dt <= 0.0f) return;
    CarTrafficState& X = *cars_x_;
    static const bool off = std::getenv("VIBE_NO_SIREN") != nullptr;
    static const bool lg = std::getenv("VIBE_LOG_TRAFFIC") != nullptr;
    static const float kGain = std::getenv("VIBE_SIREN_GAIN") ? float(std::atof(std::getenv("VIBE_SIREN_GAIN"))) : 1.0f;
    constexpr float kLevel = 0.55f;                     // how loud it is beside the car (1 = the clip as written)
    const sound_space::Shape S = sound_space::kSirenShape;
    const uint8_t kOn = npc::kCarPolice | npc::kCarSiren;
    auto sounds = [&](const npc::View& v) { return v.kind == npc::Kind::Car && !v.hidden && ((v.style & kOn) == kOn || ((v.style & npc::kCarAmbulance) && (v.style & npc::kCarSiren) && std::abs(v.speed) > 0.5f)); };      // (an ambulance's only while it drives out: at a case its lamps flash, the siren is off - npc/medic.h)
    // VIBE_TEST_SIREN=stay: once, the eye is put 12 m beside the nearest police car that drives
    // with its siren on, and stays there (with VIBE_TEST_HOLD) - the car drives away: the fade
    // read as numbers (VIBE_LOG_TRAFFIC).
    if (static const bool stay = std::getenv("VIBE_TEST_SIREN") && std::string(std::getenv("VIBE_TEST_SIREN")) == "stay"; stay && !X.siren_test_placed && frame_number_ > 30) {
        int best = -1; float bd = 1e18f;
        for (size_t i = 0; i < npc_views_.size(); ++i) {
            const npc::View& v = npc_views_[i];
            if (!sounds(v) || v.speed < 15.0f) continue;
            const float d = glm::distance(v.pos, player_.position);
            if (d < bd) { bd = d; best = int(i); }
        }
        if (best >= 0) {
            const npc::View& v = npc_views_[size_t(best)];
            player_.position = v.pos + glm::vec3(std::cos(v.yaw), 0.0f, std::sin(v.yaw)) * 12.0f + glm::vec3(0.0f, 1.2f, 0.0f);
            player_.velocity = glm::vec3(0.0f);
            prev_player_position_ = player_.position;
            globe_moved_player_ = true;                 // (VIBE_TEST_HOLD holds this place now)
            X.siren_test_placed = true;
            log::infof("[traffic] siren test: the eye stands at (%.1f, %.1f, %.1f), 12 m beside police car %d that drives %.1f m/s", player_.position.x, player_.position.y, player_.position.z, best, double(v.speed));
            return;                                     // (the listener is there from the next frame)
        }
    }
    // (the two sounds: the police's wail and yelp, the ambulance's two-tone - engine/siren_synth.h; tracked files,
    //  written here only when one is missing; loaded the first time a siren of that kind is to be heard)
    auto clip_of = [](int kind) { return kind == 1 ? ClipID::SirenAmbulance : ClipID::Siren; };
    auto clip_ready = [&](int kind) {
        int& st = X.siren_clip[kind];
        if (st == 0) {
            const siren::Kind k = kind == 1 ? siren::Kind::Ambulance : siren::Kind::Police;
            const char* path = siren::siren_path(k);
            std::error_code ec;
            const bool made = !std::filesystem::exists(path, ec) && siren::write_siren_wav(path, k);
            st = std::filesystem::exists(path, ec) ? 1 : -1;
            if (st > 0) audio_->load_clip(clip_of(kind), path);
            log::infof("[traffic] the %s siren's sound: %s%s", kind == 1 ? "ambulance" : "police", st > 0 ? path : "could not be written - none", made ? " (made now: 16 s, engine/siren_synth.h)" : "");
        }
        return st > 0;
    };
    const glm::vec3 eye = player_.eye_position();
    std::vector<uint8_t> seen(npc_views_.size(), 0);       // (every view: the ambulances' come after the NPC world's - medic_world.cpp)
    if (!off && globe::current().home) {
        for (size_t i = 0; i < npc_views_.size(); ++i) {
            const npc::View& v = npc_views_[i];
            if (!sounds(v)) continue;
            const glm::vec3 pos = v.pos + glm::vec3(0.0f, 1.5f, 0.0f);      // (the roof)
            const float d = glm::distance(pos, eye);
            auto it = X.sirens.find(int(i));
            // (an agent's number that now belongs to another car somewhere else: not this siren
            // moved - the old one fades where it was, the new one comes up where it is)
            if (it != X.sirens.end() && glm::distance(pos, it->second.pos) > 60.0f) { world_sound_->source_stop(it->second.src); X.sirens.erase(it); it = X.sirens.end(); }
            if (it == X.sirens.end()) {
                if (d >= S.hear_m) continue;
                const int kind = (v.style & npc::kCarAmbulance) ? 1 : 0;
                if (!clip_ready(kind)) continue;
                const uint32_t h = world_sound_->source_start(clip_of(kind), S, true, float(i % 7) * 2.3f);
                if (!h) continue;
                CarTrafficState::Siren s; s.src = h; s.kind = kind;
                it = X.sirens.emplace(int(i), s).first;
                if (lg) log::infof("[traffic] siren of police car %d: begins to sound, %.0f m from the eye", int(i), double(d));
            } else if (d > S.hear_m + 60.0f) {          // (silent since hear_m: let go, with a margin so that it is not started and stopped at the edge)
                world_sound_->source_stop(it->second.src);
                X.sirens.erase(it);
                if (lg) log::infof("[traffic] siren of police car %d: out of hearing, %.0f m from the eye", int(i), double(d));
                continue;
            }
            seen[i] = true;
            CarTrafficState::Siren& s = it->second;
            s.pos = pos;
            // (its speed: the NPC engine's own, along its nose - exact, as for the engines' sound)
            const glm::vec3 vel = glm::vec3(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)) * v.speed;
            const AudioEngine::Heard heard = world_sound_->source_update(s.src, pos, vel, kLevel * kGain, 1.0f);
            s.log_t -= dt;
            if (lg && s.log_t <= 0.0f) {
                s.log_t += 0.5f; if (s.log_t < 0.0f) s.log_t = 0.5f;
                bool drawn = false;
                for (const NpcCar& nc : npc_cars_) if (nc.agent == int(i)) { drawn = true; break; }
                log::infof("[traffic] siren of police car %d: %6.1f m from the eye, gain %.5f (%6.1f dB), low-pass %4.0f Hz, pitch x%.4f, pan %+.2f, reverb %.5f, blocked %.2f, %.1f m/s, car %s", int(i), double(heard.distance),
                           double(heard.gain), heard.gain > 0.0f ? 20.0 * std::log10(double(heard.gain)) : -999.0, double(heard.cutoff_hz), double(heard.doppler), double(heard.pan), double(heard.send),
                           double(heard.occlusion), double(v.speed), drawn ? "drawn" : "not drawn");
            }
        }
    }
    // (the players' ambulances with the siren on - car_work_tick: key 100000 + its number in jeep_all_)
    std::vector<int> pseen;
    if (!off && globe::current().home && X.siren_clip[1] >= 0)
        for (size_t pi = 0; pi < jeep_all_.size(); ++pi) {
            const JeepState& J = *jeep_all_[pi];
            if (!J.posed || !J.siren || dir_kind(J.dir) != npc::kAmbulance) continue;
            const glm::vec3 pos = glm::vec3(J.st.body[3]) + glm::vec3(0.0f, 1.5f, 0.0f);
            const int key = 100000 + int(pi);
            auto it = X.sirens.find(key);
            if (it == X.sirens.end()) {
                if (glm::distance(pos, eye) >= S.hear_m) continue;
                if (!clip_ready(1)) continue;
                const uint32_t h = world_sound_->source_start(clip_of(1), S, true, float(pi % 7) * 2.3f);
                if (!h) continue;
                CarTrafficState::Siren s; s.src = h; s.kind = 1;
                it = X.sirens.emplace(key, s).first;
            }
            pseen.push_back(key);
            it->second.pos = pos;
            world_sound_->source_update(it->second.src, pos, J.st.velocity, kLevel * kGain, 1.0f);
        }
    // (switched off, taken, gone, another part of the planet: it fades out where it was)
    for (auto it = X.sirens.begin(); it != X.sirens.end();) {
        if ((it->first >= 0 && size_t(it->first) < seen.size() && seen[size_t(it->first)]) || std::find(pseen.begin(), pseen.end(), it->first) != pseen.end()) { ++it; continue; }
        world_sound_->source_stop(it->second.src);
        if (lg) log::infof("[traffic] siren of police car %d: off", it->first);
        it = X.sirens.erase(it);
    }
}

}  // namespace vibe
