// The players' cars and where they stand at the start (init_jeep), one car read from its files (jeep_load), all let go.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/resource.h"
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/tow_yard.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/packages.h"

namespace vibe {
namespace {
// (the cars' mesh files parsed once while the car list is made - init_jeep: several cars share a
//  model in other paint; each still gets meshes of its own, its damage dents them - then dropped)
std::map<std::string, std::vector<game::MeshGroup>> g_mesh_file_cache;
bool g_mesh_file_cache_on = false;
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
    { "s_burnt",       -2, { .105f,.115f,.33f }, 1.f, {}, false },      // (titanium that has been blue hot: the tips of the race cars' pipes)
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
}  // namespace
// (2026-12-10: the tow yard's own recovery truck - a players' car; works_world.cpp draws its deck on it)
static const void* g_yard_truck = nullptr;
const void* tow_yard_truck() { return g_yard_truck; }

void CarStreamSys::init_jeep() {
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
        eng.jeep_all_.push_back(c);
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
        if (static const char* e = std::getenv("VIBE_TEST_CAR_PAINT"); e) {      // VIBE_TEST_CAR_PAINT=<car>:<r>,<g>,<b>: that car of VIBE_TEST_CAR's numbers in another colour (linear; a film)
            int car = -1; glm::vec3 col{ 0.0f };
            if (std::sscanf(e, "%d:%f,%f,%f", &car, &col.x, &col.y, &col.z) == 4 && car == int(eng.jeep_all_.size())) paint.tint = col;
        }
        for (size_t i = 0; i < c->painted.size(); ++i)
            if (c->painted[i]) {
                auto& g=eng.jeep_draw_[c->draw_first+i];
                g.tint=g.fallback=paint.tint;
                const auto coat=cup_bay>=0 ? car_paint::livery(finish,true):car_paint::Finish{finish,finish};
                g.tex_albedo=coat.albedo;
                g.tex_normal=coat.normal;
            }
        if (legs >= 0.0f) c->legs = legs;
        c->access = lock;
        eng.jeep_all_.push_back(c);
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
    if (!eng.jeep_all_.empty() && eng.jeep_all_.back()->dir == "assets/ambulance" && places::home().find("hospital")) {
        const glm::vec3 at = places::home().origin("hospital");
        g_spot_cars.push_back({ eng.jeep_all_.back(), glm::vec3(at.x + 38.6f, at.z - 16.5f, 3.14159265f) });      // (nose south, toward the way in)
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
                if (c->painted[i]) { CastleMeshGpu& g = eng.jeep_draw_[c->draw_first + i]; g.tex_albedo = g.tex_normal = L.finish; }
            eng.jeep_all_.push_back(c);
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
                    if (c->painted[i]) { CastleMeshGpu& g = eng.jeep_draw_[c->draw_first + i]; g.tex_albedo = g.tex_normal = -15; }
                if (!eng.jeep_all_.empty() && eng.jeep_all_[0]->dir == c->dir) c->tune = eng.jeep_all_[0]->tune;
                eng.jeep_all_.push_back(c); g_hill_cars.push_back(c);
            }
            const Livery dusty[] = { { 7, { 0.42f, 0.24f, 0.10f }, -15 }, { 41, { 0.46f, 0.40f, 0.20f }, -15 } };      // (the orange and the yellow, faded and dusty)
            for (const Livery& L : dusty) {
                glm::vec3 paint = L.paint;
                JeepState* c = jeep_load("assets/banger", "car_" + std::to_string(L.number) + ".json", &paint, [&](JeepState& j){ banger(j.tune); });
                if (!c) continue;
                for (size_t i = 0; i < c->painted.size(); ++i)
                    if (c->painted[i]) { CastleMeshGpu& g = eng.jeep_draw_[c->draw_first + i]; g.tex_albedo = g.tex_normal = L.finish; }
                eng.jeep_all_.push_back(c); g_hill_cars.push_back(c);
            }
            const size_t before = eng.jeep_all_.size();
            add("assets/pickup", { 0.36f, 0.31f, 0.24f }, pickup, -1.0f, -15);      // (a farm pickup, the colour of the track's dust)
            if (eng.jeep_all_.size() > before) g_hill_cars.push_back(eng.jeep_all_.back());
        }
    }
    // (2026-12-05, the owner: "there is only one jeep. make it more common": a third jeep, sand-coloured, with the
    //  pavilion's cars - and a third of the SUVs of the traffic, the car parks and the commuters are jeeps now:
    //  npc/car_kinds.h kJeep. After every other car: the ones before keep their numbers.)
    if (!std::getenv("VIBE_NO_MORE_JEEPS")) {      // VIBE_NO_MORE_JEEPS=1: no third players' jeep (the SUVs shown as jeeps stay)
        glm::vec3 sand(0.55f, 0.47f, 0.32f);
        if (JeepState* c = jeep_load("assets/jeep", "jeep.json", &sand)) {
            if (!eng.jeep_all_.empty() && eng.jeep_all_[0]->dir == c->dir) c->tune = eng.jeep_all_[0]->tune;
            eng.jeep_all_.push_back(c);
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
    // into the airfield's mesh): players' cars from the start, standing where they stood (levels/city/airfield/vehicles.spots,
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
        if (std::ifstream f(res::where("asset:airfield/vehicles.spots")); f) {
            std::string line;
            while (std::getline(f, line)) {
                std::istringstream ss(line); std::string w; Spot s;
                if ((ss >> w) && w == "car" && (ss >> s.kind >> s.x >> s.y >> s.hd)) spots.push_back(s);
            }
        }
        const glm::vec3 base = places::home().origin("airfield");
        for (const Spot& s : spots) {
            const size_t before = eng.jeep_all_.size();
            if (s.kind == "tug") add("assets/tug", { 0.80f, 0.60f, 0.05f }, tug, -1.0f, -15);
            else if (s.kind == "refueller") add("assets/refueller", { 0.17f, 0.19f, 0.10f }, refueller, -1.0f, -15);
            else if (s.kind == "crashtender") add("assets/crashtender", { 0.62f, 0.035f, 0.025f }, tender, -1.0f, -6);
            else if (s.kind == "truck") add("assets/truck", { 0.17f, 0.19f, 0.10f }, truck, -1.0f, -15);
            if (eng.jeep_all_.size() > before)      // (game x = origin x + x, z = origin z - y; the heading from +y toward +x is the car's -yaw)
                g_spot_cars.push_back({ eng.jeep_all_.back(), glm::vec3(base.x + s.x, base.z - s.y, -s.hd) });
        }
    }
    // THE SPOTTERS' CARS (2026-12-07, the owner: "a parking spot ... park a few NPC cars"): three players' cars in the bays
    // of the spotters' viewpoint at the hill track's end (engine/spotting.h kBays; the place is a package) - enterable,
    // driven, solid and sent over the network as every players' car is; their models are shared with the other cars of
    // their kind (car_part_key). After every other car: the ones before keep their numbers. VIBE_NO_SPOTTING=1: none.
    if (!std::getenv("VIBE_NO_SPOTTING") && !std::getenv("VIBE_NO_HILL_TRACK")) {
        const glm::vec3 at = places::home().origin(spotting::kId, spotting::kAt);
        auto park = [&](int bay, const char* dir, car_colour::Factory paint, auto tune) {
            const size_t before = eng.jeep_all_.size();
            add(dir,paint,tune,-1.f,-13);
            if (eng.jeep_all_.size() > before)
                g_spot_cars.push_back({eng.jeep_all_.back(), {at.x+spotting::kBays[bay].x,at.z+spotting::kBays[bay].y,-spotting::kBayYaw}});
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
        if (eng.sys<TowYardSys>().tow_yard_truck_spot(pos, heading)) {
            const size_t before = eng.jeep_all_.size();
            add("assets/towtruck", { 0.86f, 0.62f, 0.05f }, tow_tune, -1.0f, -6);
            if (eng.jeep_all_.size() > before) {
                g_yard_truck = eng.jeep_all_.back();
                g_spot_cars.push_back({ eng.jeep_all_.back(), glm::vec3(pos.x, pos.z, -heading) });      // (a car's yaw turns the other way)
            }
        }
    }
    std::unordered_map<const JeepState*,float> equipment_load;
    // The west face of row zero is outside the commuter aisles. Leave a bay
    // between vans for door clearance. Append to keep existing player car IDs.
    if (places::home().find("tower")) {
        const glm::vec3 at = places::home().origin("tower");
        auto fleet = [&](const char* path, glm::vec3 paint, float load, float north, bool panel) {
            const size_t before = eng.jeep_all_.size();
            add(path, paint, [&](PhysicsWorld::VehicleDesc& t) {
                if (panel) van(t); else pickup(t);
                t.mass += load;
                t.com_height += load * 0.00016f;
                t.front_weight -= load * 0.00009f;
            }, -1.0f, -15);
            if (eng.jeep_all_.size() > before) {
                equipment_load.emplace(eng.jeep_all_.back(),load);
                g_spot_cars.push_back({eng.jeep_all_.back(), {at.x + 10.1f, at.z - north, -1.5707963f}});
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
            const size_t before=eng.jeep_all_.size();
            add(entry.model(),entry.paint,[&](auto& t){ northbank::race_tune(t,entry.formula); },
                1.f,northbank::body_finish(bay),car_access::Mode::Open,bay);
            if (eng.jeep_all_.size()==before) return;
            const auto p=northbank::garage(bay);
            g_spot_cars.push_back({eng.jeep_all_.back(),{at.x+p.x,at.z+p.y,-northbank::garage_yaw(bay)}});
        };
        racer(northbank::apron_bay);
        const auto count=eng.jeep_all_.size();
        add("assets/luma",{{.85f,.055f,.028f},car_colour::vermilion},[&](auto& t) {
            roadster(t);
            t.mass=1025.f; t.engine_torque=322.f; t.gears={3.23f,2.13f,1.53f,1.18f,.96f,.78f};
            t.final_drive=3.85f; t.shift_time=.2f; t.grip=1.16f; t.drag=.51f; t.brake_torque=2950.f;
        },-1.f,-6);
        if (eng.jeep_all_.size()>count)
            g_spot_cars.push_back({eng.jeep_all_.back(),{at.x-27.f,at.z+24.f,-1.5707963f}});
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
    if (eng.jeep_all_.empty()) return;
    // HANDLING, 2026-11-27 ("feels a bit sluggish, as if gravity is too low"). Every kind: it
    // falls at 1.45 g (lands sooner off a crest, floats less), springs a little stiffer and
    // better damped (the body settles in one swing), the tyres a little more grip, the engine
    // spins up faster. Steering is quicker in jeep_tick (kSteerRate). Measured with
    // VIBE_TEST_JEEP_PERF (docs/ARCHITECTURE.md "Handling, 2026-11-27"). VIBE_CAR_TUNE=old: as before.
    g_car_tune_old = std::getenv("VIBE_CAR_TUNE") && std::string(std::getenv("VIBE_CAR_TUNE")) == "old";
    if (!g_car_tune_old)
        for (JeepState* c : eng.jeep_all_) {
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
        for (JeepState* c : (offroad ? eng.jeep_all_ : std::vector<JeepState*>{})) {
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
        for (JeepState* c : (none || !eng.cdmg_ ? std::vector<JeepState*>{} : eng.jeep_all_)) {
            const std::string leaf = c->dir.substr(c->dir.find_last_of("/\\") + 1);
            const npc::CarHandling* hd = npc::car_handling(leaf.c_str());
            if (!hd) continue;
            const bool listed = !want.empty() && want != "1" && want != "all";
            const bool on = want == "all" ? true : listed ? ("," + want + ",").find("," + leaf + ",") != std::string::npos : hd->on;
            if (!on) continue;
            const car_damage::Cage* cg = eng.cdmg_->cage_of(c->dir);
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
    if (eng.cdmg_) for (auto& kv : eng.cdmg_->models) if (kv.second) kv.second->pack_spare(kept);
    // (the bus: out of the players' cars, parked far under the world - only its copies are drawn)
    for (size_t i = 0; i < eng.jeep_all_.size(); ++i)
        if (dir_kind(eng.jeep_all_[i]->dir) == npc::kBus) {
            eng.bus_model_ = eng.jeep_all_[i];
            eng.jeep_all_.erase(eng.jeep_all_.begin() + ptrdiff_t(i));
            eng.sys<CarGroundSys>().jeep_park(*eng.bus_model_, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
            eng.bus_model_->posed = false;
            break;
        }
    // (the recovery truck, the same way: only the model the NPC pool and a taken one copy)
    for (size_t i = 0; i < eng.jeep_all_.size(); ++i)
        if (dir_kind(eng.jeep_all_[i]->dir) == npc::kTow) {
            g_tow_model = eng.jeep_all_[i];
            eng.jeep_all_.erase(eng.jeep_all_.begin() + ptrdiff_t(i));
            eng.sys<CarGroundSys>().jeep_park(*TOW_MODEL, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
            TOW_MODEL->posed = false;
            break;
        }
    for (auto it=eng.jeep_all_.begin(); it!=eng.jeep_all_.end();) {
        const int k=dir_kind((*it)->dir);
        if (k!=npc::kMilitaryModel && k!=npc::kArmourModel) { ++it; continue; }
        g_reserve[k-npc::kMilitaryModel]=*it;
        eng.sys<CarGroundSys>().jeep_park(**it,glm::vec3(0,-20000,0),0.f);
        (*it)->posed=false;
        it=eng.jeep_all_.erase(it);
    }
    // (2026-12-10: the police car, the same way: the pool lends its model to the player on entry)
    for (size_t i = 0; i < eng.jeep_all_.size(); ++i)
        if (dir_kind(eng.jeep_all_[i]->dir) == npc::kPoliceCar) {
            g_police_model = eng.jeep_all_[i];
            eng.jeep_all_.erase(eng.jeep_all_.begin() + ptrdiff_t(i));
            eng.sys<CarGroundSys>().jeep_park(*POLICE_MODEL, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
            POLICE_MODEL->posed = false;
            break;
        }
    // (2026-12-05: the road roller, the same way: only the model a taken one copies - works_world.cpp draws the teams')
    for (size_t i = 0; i < eng.jeep_all_.size(); ++i)
        if (dir_kind(eng.jeep_all_[i]->dir) == npc::kRoller) {
            g_roller_model = eng.jeep_all_[i];
            eng.jeep_all_.erase(eng.jeep_all_.begin() + ptrdiff_t(i));
            eng.sys<CarGroundSys>().jeep_park(*ROLLER_MODEL, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
            ROLLER_MODEL->posed = false;
            break;
        }
    // A CAR'S KEY (net_state.h car_key_*): the same car has the same key on every machine, whatever its number in
    // this list; two alike (folder, file, paint) are told apart by how many came before. The list's keys in the log:
    // two machines whose lines differ number their cars differently (another build or set of assets).
    {
        std::string keys;
        std::vector<uint16_t> base;
        for (const JeepState* c : eng.jeep_all_) base.push_back(c->net_key);
        for (size_t i = 0; i < eng.jeep_all_.size(); ++i) {
            const int nth = int(std::count(base.begin(), base.begin() + ptrdiff_t(i), base[i]));
            eng.jeep_all_[i]->net_key = net::car_key_nth(base[i], nth);
            car_plate::assign(eng.jeep_draw_, *eng.jeep_all_[i], eng.jeep_all_[i]->net_key, false);
            char b[8]; std::snprintf(b, sizeof(b), " %04X", unsigned(eng.jeep_all_[i]->net_key)); keys += b;
        }
        log::infof("[jeep] the players' cars' keys (%zu):%s", eng.jeep_all_.size(), keys.c_str());
    }
    const int pick = std::getenv("VIBE_TEST_CAR") ? std::atoi(std::getenv("VIBE_TEST_CAR")) : 0;      // (tests: which one is simulated first)
    eng.jeep_ = eng.jeep_all_[size_t(std::clamp(pick, 0, int(eng.jeep_all_.size()) - 1))];
    npc_cars_init();
    log::infof("[boot] fleet staging: %zu shared parts wait for a car that shows them", eng.vehicle_uploads_.size());
}

VulkanEngine::JeepState* CarStreamSys::jeep_load(const std::string& dir, const std::string& json, const glm::vec3* paint, const std::function<void(JeepState&)>& configure) {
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
    J.draw_first = eng.jeep_draw_.size();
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
        for (auto v = json_nums(js, "exhausts"); v.size() >= 7; v.erase(v.begin(), v.begin() + 7))
            J.pipes.push_back({ v3(v, 0, {}), glm::normalize(v3(v, 3, { 0.0f, 0.0f, 1.0f })), glm::clamp(v[6], 0.01f, 0.2f) });
        if (auto v = json_nums(js, "flames"); !v.empty()) J.flames = glm::clamp(v[0], 0.0f, 1.5f);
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
    eng.sys<CarLampsSys>().car_lamps_scan(J, body_groups);      // (the lamps: indicators split by side, the lit clusters found - car_lamps.cpp)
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
    if (eng.cdmg_) {
        auto& slot = eng.cdmg_->models[dir];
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
        GpuAsyncBatch uploads(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_);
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
            } else { made.push_back(eng.sys<PackagesSys>().make_mesh_part(lm)); fresh_made.push_back(1); }
            kinds.push_back(uint8_t(car_lamps::section_of(g.name)));      // (which lamp section, if any: engine/car_lamps.h)
            bounds.push_back({ lm.bmin, lm.bmax });
            paints.push_back(g.name == "s_paint" ? 1 : 0);
            if (keep && dmodel_new) {
                CarDamageState::Model::Part P;
                P.offset = eng.jeep_draw_.size() - J.draw_first + n;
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
                dmodel->parts.back().spare=eng.vehicle_uploads_[made.back().vehicle_slot-1]->kept;
            ++n;
        }
        drop_prepared_mesh_lods();
        if (!pool_only) eng.sys<PackagesSys>().build_mesh_part_blas(made, true);      // (compacted once built: state/part_blas.h - the records are copied whole below, or with their blas_id)
        if (!pool_only) {
            size_t k = 0;
            for (auto& g : groups) {
                if (g.mesh.idx.empty()) continue;
                const size_t gi = size_t(&g - groups.data());
                if (made_fresh[k]) { eng.jeep_owned_.push_back(made[k]); if (!keys[gi].empty()) g_car_part_cache[keys[gi]] = made[k]; }
                ++k;
            }
        }
        for (int c = 0; c < copies; ++c)
            for (size_t i = 0; i < made.size(); ++i) { eng.jeep_draw_.push_back(made[i]); J.local.push_back(bounds[i]); J.kind.push_back(kinds[i]); J.painted.push_back(paints[i]); }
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
            if (dmodel_new && eng.cdmg_) eng.cdmg_->models.erase(dir);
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
        const size_t mark = eng.jeep_draw_.size(), marks = J.local.size();
        J.n_wheel = add_file(base + "/wheel.mesh", 2);
        const size_t nr = add_file(base + "/wheel_rear.mesh", 2);
        if (nr != J.n_wheel) {
            log::warnf("[jeep] %s/wheel_rear.mesh has %zu parts, wheel.mesh %zu: the front wheel all round", dir.c_str(), nr, J.n_wheel);
            eng.jeep_draw_.resize(mark); J.local.resize(marks); J.painted.resize(marks);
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
        log::warnf("[jeep] %s/*.mesh missing - no such car", dir.c_str()); eng.jeep_draw_.resize(J.draw_first);
        if (dmodel_new && eng.cdmg_) eng.cdmg_->models.erase(dir);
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
        float r = 0.0f, high = 0.0f;
        for (size_t i = J.n_body + 4 * J.n_wheel; i < J.local.size(); ++i) {
            r = std::max({ r, std::abs(J.local[i].first.x), std::abs(J.local[i].second.x) });
            high = std::max({ high, std::abs(J.local[i].first.y), std::abs(J.local[i].second.y) });
        }
        J.yoke = high < 0.7f * r;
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
            P.offset = eng.jeep_draw_.size() - J.draw_first;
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
            std::vector<CastleMeshGpu> made{ eng.sys<PackagesSys>().make_mesh_part(lm) };
            eng.sys<PackagesSys>().build_mesh_part_blas(made, true);      // (compacted: state/part_blas.h)
            eng.jeep_owned_.push_back(made[0]);
            eng.jeep_draw_.push_back(made[0]);
        } else {
            eng.jeep_draw_.push_back(stage_vehicle_part(std::move(lm),-1));
            if (dmodel_new) dmodel->parts.back().spare=eng.vehicle_uploads_.back()->kept;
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

void CarStreamSys::destroy_jeep() {
    eng.sys<CarCrashSys>().car_damage_destroy();                   // (the damaged cars' own meshes, the fallen pieces: car_damage.cpp)
    for (JeepState* c : eng.jeep_all_) if (c->patch_busy && c->patch_job.valid()) c->patch_job.wait();
    if (eng.physics_ && eng.jeep_) eng.physics_->vehicle_remove();
    for (auto& t : eng.vehicle_uploads_) if (t->coming) eng.jeep_owned_.push_back(t->next);
    eng.vehicle_stream_.reset(); eng.vehicle_uploads_.clear();      // (joins its workers)
    eng.jeep_draw_.clear();
    eng.sys<PackagesSys>().destroy_mesh_parts(eng.jeep_owned_);
    ++g_car_part_gen;      // (the shared car parts' cache: their buffers were jeep_owned_'s)
    for (JeepState* c : eng.jeep_all_) delete c;
    delete TOW_MODEL; g_tow_model = nullptr;
    delete POLICE_MODEL; g_police_model = nullptr;
    for (auto& m : g_reserve) { delete static_cast<JeepState*>(m); m=nullptr; }
    delete ROLLER_MODEL; g_roller_model = nullptr; g_spot_cars.clear(); g_yard_truck = nullptr;
    if (eng.audio_) for (auto& kv : eng.car_voices_) eng.world_sound_->engine_stop(kv.second);
    if (eng.audio_) for (auto& kv : g_roll) eng.world_sound_->source_stop(kv.second);
    g_roll.clear();
    eng.sys<PilotSys>().pilot_audio_stop();
    eng.car_voices_.clear();
    if (eng.cars_x_) {
        if (eng.audio_) for (auto& kv : eng.cars_x_->sirens) eng.world_sound_->source_stop(kv.second.src);
        eng.cars_x_->sirens.clear();
        if (eng.audio_) for (auto& kv : eng.cars_x_->horns.voices) if (kv.second.src) eng.world_sound_->source_stop(kv.second.src);
        eng.cars_x_->horns.voices.clear();
        for (auto& axle : eng.cars_x_->tread) {
            if (eng.audio_ && axle.stream) eng.world_sound_->stream_stop(axle.stream);
            axle.stream=0;
            axle.contact={};
            axle.tail=0;
        }
        if (eng.audio_ && eng.cars_x_->road_snd) eng.world_sound_->stream_stop(eng.cars_x_->road_snd);
        eng.cars_x_->road_snd = 0;
    }
    for (NpcCar& c : eng.npc_cars_) delete c.car;
    eng.npc_cars_.clear();
    eng.jeep_all_.clear();
    eng.jeep_ = nullptr;
}

}  // namespace vibe
