// MINI GAMES in the world, and the first one: THE DIRT TRACK'S RACE (2026-12-06; docs/ARCHITECTURE.md "Mini games").
//
// The rules are not here: game/minigame.h (a mini game's start circle and its phases: idle -> armed -> countdown ->
// running -> finished -> resetting -> idle), game/race.h (gates, laps, places, the AI drivers), game/race_cars.h (an
// AI car's own world: a grid of heights, the other cars as moving boxes). This file is what the engine adds:
//
//   minigame_place   where THE PIT stands and the game's spots in it: the marks of the place package race_pit (the ring and the pit themselves are that package's)
//   minigame_drive   after the driver's controls: a race car held on the grid through the count, the player's car
//                    when a crew member (or a test's autopilot) has the wheel;
//   minigame_tick    after the physics: the phases, the three AI cars (each a cage car of its own - the driven car's
//                    physics, not a rail), the laps, the crew that brings the cars back to the grid and mends them;
//   minigame_views   the three drivers, the four mechanics and the crew's pickup, as people and a car of the NPC
//                    world's renderer (npc_tick);
//   minigame_hud     the label over the circle, the prompt, the lights, the places, the results, the cash.
//
// In a race each driver's own chassis advances on the player's fixed clock.
// Nearby cars share contacts. Each keeps its own terrain and rail queries.
// Outside that group the crew and parked cars still use moving boxes.
//
// SINGLE PLAYER. Nothing of this goes over the network: with other players in the session the circle says so and
// does not arm.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "race_game_city.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/race_seat.h"
#include "engine/northbank_rails.h"
#include "engine/northbank_surface.h"
#include "engine/northbank_cars.h"
#include "engine/vk_engine/state/roadside_break.h"
#include "engine/vk_engine/state/car_damage.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/ui/hud_style.h"
#include "engine/audio.h"
#include "engine/window.h"
#include "engine/vk_engine/player/animlab.h"
#include "engine/vk_engine/state/environment.h"
#include <GLFW/glfw3.h>
#include <deque>
#include <glm/gtc/quaternion.hpp>
#include "engine/banger.h"
#include "engine/cage_car.h"
#include "engine/race_field.h"
#include "engine/car_damage.h"
#include "engine/car_service.h"
#include "engine/car_measure.h"
#include "game/car_review.h"
#include "engine/globe.h"
#include "engine/log.h"
#include "engine/net/net.h"
#include "engine/physics_world.h"
#include "engine/race_track.h"
#include "engine/resource.h"
#include "engine/region_tile.h"
#include "engine/terrain.h"
#include "engine/world_places.h"
#include "engine/world_sound.h"
#include "game/level.h"
#include "game/minigame.h"
#include "game/race.h"
#include "game/race_weekend.h"
#include "game/circuit_strategy.h"
#include "game/race_cars.h"
#include "npc/car_kinds.h"
#include "npc/npc.h"
#include "engine/fn_part.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace vibe {
long long& player_cash();      // (the one wallet: engine/vk_engine/player/wallet.cpp)
namespace {
namespace mg = game::minigame;
namespace race = game::race;

bool log_on() { static const bool on = std::getenv("VIBE_LOG_RACE") != nullptr; return on; }      // VIBE_LOG_RACE=1: the mini game's phases, every lap, a car put back, the crew's steps, the results
bool off() { static const bool o = std::getenv("VIBE_NO_MINIGAMES") != nullptr; return o; }      // VIBE_NO_MINIGAMES=1: no start circle, no pit, no race (the track as before 2026-12-06)
// VIBE_TEST_RACE=run | quick | results | wreck | armed | leave | northbank (a test): the player is put in the circle, then (all but
// `armed`) in a car that an autopilot races; `quick`: one lap; `results`: one lap, and he stays at the results board;
// `wreck`: 25 s after the start his car is thrown on its roof beside the track and he gets out. `leave`: 4 s after GO
// his car is set down outside the race's area and stands there: the warning, then RACE FAILED (2026-12-08).
// Pictures on the way: build/trshot/race_shot_<count|start|mid|results|crew|leave_warn|leave_failed>.png (without the HUD)
const char* test_mode() { static const char* m = std::getenv("VIBE_TEST_RACE"); return m; }      // VIBE_TEST_RACE=run|quick|results|wreck|armed|leave: a race run by hooks (see above)

const glm::vec3 kAway(0.0f, -20000.0f, 0.0f);
// WHERE THE PIT STANDS: about here - east of the start straight, past the line, on the paddock's terrace; its long side
// along the track. Since 2026-12-07 the exact place is the PIT LANE's (home.track `pit`, race_track::pit_offset): the
// piece's lane (pit.col `lane`) is laid on the lane's middle beside the track's line here, so the garages face the
// lane's dirt and its wall stands between the lane and the track.
constexpr int   kRacers = 3, kCrew = 4, kPeople = kRacers + kCrew;
constexpr float kStep = 1.0f / 120.0f;
constexpr float kDirtGrip = 0.86f, kDirtDrag = 0.012f, kGravity = 14.2f;      // (the track's dirt and the cars' gravity: tests/test_race_track.cpp)
constexpr uint32_t kFakeOwner = cage_car::RaceField::local_owner;

float yaw_of(glm::vec2 f) { return std::atan2(f.x, -f.y); }
glm::vec2 dir_of(float yaw) { return glm::vec2(std::sin(yaw), -std::cos(yaw)); }
float turn_to(float a, float b, float max) { float d = std::remainder(b - a, 6.2831853f); return a + std::clamp(d, -max, max); }

enum class Job : uint8_t { None, Fetch, Fix, Home, Dock, Check, Done };
const char* job_name(Job j) { static const char* k[] = { "none", "fetch", "fix", "home", "dock", "check", "done" }; return k[int(j)]; }

struct Person {
    glm::vec3 pos{0.0f};
    float yaw = 0.0f, speed = 0.0f;
    npc::Pose pose = npc::Pose::Stand;
    bool  shown = true;
    int   car = -1;                    // sitting at this car's wheel
    int   task = -1;                   // a crew member: the car it is busy with
    glm::vec2 home{0.0f}; float home_yaw = 0.0f;
};

struct RaceCar {
    void* J = nullptr;                 // (a JeepState: the engine's private name - JS(c) inside its functions)
    int   slot = 0;                    // the grid slot it stands on, or goes to
    int   who = -1;                    // who has the wheel: -1 nobody, 0..6 a person of this file, 100 the player
    std::unique_ptr<cage_car::Car> sim;      // its own physics, while it is not the car the physics simulates
    std::vector<race::Solid> obstacles;
    race::CarWorld world;
    PhysicsWorld::VehicleState previous{};  // last frame drawn, distinct from the last physics tick
    cage_car::RaceMotion motion;
    bool shared=false;
    float acc = 0.0f;
    race::Driver drv;
    race::Progress prog;
    int   tune = 0;
    Job   job = Job::None;
    float job_t = 0.0f, wait_t = 0.0f, hit_cool = 0.0f;
    glm::vec3 hit_local{0};
    race::DriverOut out;               // what its driver wants now
    float s = 0.0f, d = 0.0f; bool on_line = false;
    glm::vec2 along{0,-1};
    float stopped=0, slipstream=0;
    race::Strategy strategy;
    glm::vec3 velocity{0};
    bool  jumped = false;              // its own physics was set somewhere new this frame (made, put back): no motion drawn across it
};

struct Pickup { int phase = 0; std::vector<glm::vec2> path; size_t seg = 0; glm::vec3 pos{0.0f}; float yaw = 0.0f, speed = 0.0f; int crew = -1, car = -1; float wait = 0.0f; glm::vec2 home{0.0f}; float home_yaw = 0.0f; };

struct RaceGame {
    bool paved = false;
    std::vector<race::Solid> barriers;
    std::array<glm::vec2,race::fleet> garage{};
    race::Weekend weekend;
    race::RaceControl flags;
    TrackSetup tune;
    Stint stint;
    int row=0, laps=2, n=race::kCars;
    bool start_requested = false;
    bool loaded = false, usable = false;
    std::vector<mg::Def> defs;
    mg::Def def;
    mg::Config cfg;
    mg::Machine M;
    glm::vec2 circle{0.0f};
    const race_track::Track* T = nullptr;
    race::Course C;
    std::vector<race_track::Slot> slots;
    float slot_s[race::grid]{}, slot_d[race::grid]{};
    std::vector<RaceCar> car=std::vector<RaceCar>(race::kCars);
    cage_car::RaceField field;
    bool cars_found = false;
    race::HeightGrid G; int g_row = 0; bool g_ok = false;
    std::array<Person, kPeople> people;
    Pickup truck;
    // the pit
    bool pit = false; glm::vec2 pit_at{0.0f}, pit_f{0.0f, -1.0f}, pit_r{1.0f, 0.0f}; float pit_y = 0.0f, pit_hx = 12.5f, pit_hz = 7.0f, pit_slab = 0.06f;
    float slab_z0 = -7.0f, slab_z1 = 7.0f, lane_z = -2.5f;       // (pit.col `slab`, `lane`: the concrete's depth across, the lane's middle)
    struct Spot { std::string name; glm::vec2 p; float yaw; };
    std::vector<Spot> spots;
    // the race
    int   player_car = -1;
    race::PitStop service;
    race::SurfaceHistory asphalt;
    race::LapTrace trace;
    bool telemetry=false;
    float race_t = 0.0f, out_t = 0.0f, flip_t = 0.0f, hold_t = 0.0f, go_t = -100.0f, all_done_t = 0.0f;
    race::Order order{ 0, 1, 2, 3, 4, 5 };
    race::Order result{ 0, 1, 2, 3, 4, 5 };       // the board's rows (kept through Finished and Resetting)
    std::array<float, race::grid> res_time{}, res_best{};
    std::array<bool, race::grid> res_fin{};
    bool  have_result = false;
    int   lights = 0; float toast_t = 0.0f; std::string toast;
    float pay_t = 0.0f;
    float warn = -1.0f, from_area = 0.0f, fail_t = 0.0f;      // left the race's area: the warning's seconds left, how far out; the FAILED board's time
    race::Driver auto_drv;             // the test's autopilot
    bool  test_use = false;
    int   test_stage = 0; float test_t = 0.0f; bool test_shot[9]{};
};
RaceGame g, standby;
race_track::Track north_track;

std::array<race::Progress,race::grid> progress() {
    std::array<race::Progress,race::grid> state{};
    for (int i=0;i<g.n;++i) state[i]=g.car[i].prog;
    return state;
}

bool north_test() { return test_mode() && std::string_view(test_mode()).starts_with("northbank"); }

// Keep separate cars, course, timers and terrain for the two events. Only the
// nearby one consumes input. An active race owns the controls through reset.
void select_event(glm::vec2 p) {
    if (!standby.usable || g.M.phase!=mg::Phase::Idle) return;
    const bool change=test_mode() ? north_test()!=g.paved :
        glm::distance(p,standby.circle)+100.f<glm::distance(p,g.circle);
    if (change) {
        std::swap(g,standby);
    }
}

const RaceGame::Spot* spot(const char* name) { for (const auto& s : g.spots) if (s.name == name) return &s; return nullptr; }
glm::vec2 xz(glm::vec3 p) { return glm::vec2(p.x, p.z); }
const char* who_name(int car) { return car == g.player_car ? "YOU" : race::driver_tune(g.car[size_t(car)].tune).name; }
void say(const char* fmt, ...) {
    if (!log_on()) return;
    char b[512]; va_list ap; va_start(ap, fmt); std::vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
    log::infof("[race] %s", b);
}
void toast(const std::string& s, float t = 3.0f) { g.toast = s; g.toast_t = t; }

// The ground the race is on: the land as the game has it with the track's own shape (race_track.cpp's `ground`: the
// sum the height tiles give once they are in) - the same everywhere on the lap whatever is streamed in.
float track_ground(float x, float z, float water) {
    const float h=world_ground_height(x,z,water,9);
    return g.paved ? h : h-region::ground_delta(x,z)+race_track::delta(*g.T,x,z);
}

void load_cup(const mg::Def& d,const places::Place& place,glm::vec2 at) {
    const auto file=res::read("asset:world/northbank.track");
    const auto col=res::read("pkg:northbank/circuit.col");
    std::string err;
    if (!file.ok || !col.ok || !race_track::parse(file.text(),north_track,&err)) {
        log::warnf("[race] Northbank track or collision missing: %s",err.c_str());
        return;
    }
    RaceGame& cup=standby;
    cup.T=&north_track;
    cup.C=race::course_of(north_track,48);
    cup.C.circuit=true;
    cup.slots=race_track::grid_slots(north_track);
    if (cup.slots.size()<race::grid) return;
    cup.n=race::grid; cup.car.resize(race::fleet); cup.laps=d.laps;
    if (north_test() && std::string_view(test_mode())=="northbank-qual")
        cup.weekend.format=race::Format::Championship;
    cup.def=d; cup.circle=at; cup.paved=true;
    cup.cfg.countdown=d.countdown;
    if (static const char* tc = std::getenv("VIBE_TEST_RACE_COUNT"); tc && test_mode()) cup.cfg.countdown = float(std::atof(tc));      // VIBE_TEST_RACE_COUNT=<seconds>: how long a test's race counts down (a film: the world comes in round a camera that starts far from the grid)
    if (north_test()) cup.cfg.results_max=1e9f;
    cup.pit=true; cup.pit_at=xz(place.at)+glm::vec2(0,44);
    cup.pit_y=place.at.y; cup.pit_f={1,0}; cup.pit_r={0,1};
    cup.pit_hx=160; cup.slab_z0=-21; cup.slab_z1=22;
    for (auto& person:cup.people) person.shown=false;
    for (int i=0;i<race::fleet;++i) {
        cup.garage[i]=xz(place.at)+northbank::garage(i);
        if (i==cup.n) break;
        const auto& p=cup.slots[i].p;
        race_track::Near n;
        if (!race_track::nearest(north_track,p.x,p.z,20.f,n)) return;
        cup.slot_s[i]=n.s; cup.slot_d[i]=n.d;
    }
    std::istringstream input{std::string(col.text())};
    for (std::string line;std::getline(input,line);) {
        race::Solid s;
        if (std::sscanf(line.c_str(),"box %f %f %f %f %f %f",&s.lo.x,&s.lo.y,&s.lo.z,&s.hi.x,&s.hi.y,&s.hi.z)!=6) continue;
        s.lo+=place.at; s.hi+=place.at; s.fixed=true;
        cup.barriers.push_back(s);
    }
    cup.loaded=cup.usable=!cup.barriers.empty();
    log::infof("[race] Northbank: %zu solids, %.0f m lap, %d gates",cup.barriers.size(),double(cup.C.length),cup.C.gates);
}

void load_defs() {
    if (g.loaded) return;
    g.loaded = true;
    if (off()) return;
    g.T = race_track::home();
    if (!g.T) return;
    const std::string where = res::where("asset:world/home.minigames");
    const char* path = where.c_str();
    std::ifstream f(where);
    if (!f) { log::warnf("[minigame] %s missing - no mini games", path); return; }
    std::stringstream ss; ss << f.rdbuf();
    std::string err;
    if (!mg::parse(ss.str(), g.defs, &err)) { log::errorf("[minigame] %s - %s: no mini games", path, err.c_str()); return; }
    const places::Registry& reg = places::home();
    for (const mg::Def& d : g.defs) {
        if (d.kind != "race") { log::warnf("[minigame] %s: '%s' is of a kind this build does not run (%s)", path, d.id.c_str(), d.kind.c_str()); continue; }
        glm::vec2 at;
        if (!mg::resolve(d, [&](const std::string& id, glm::vec2& o) {
                const places::Place* p = reg.find(id);
                if (!p) return false;
                o = p->has_at ? glm::vec2(p->at.x, p->at.z) : glm::vec2(0.5f * (p->a.x + p->a.z), 0.5f * (p->a.y + p->a.w));
                return true;
            }, at)) { log::warnf("[minigame] %s: '%s' is left out - the level has no place %s", path, d.id.c_str(), d.place.c_str()); continue; }
        if (d.id=="northbank") {
            if (const auto* place=reg.find(d.place);place && place->has_at) load_cup(d,*place,at);
        } else if (!g.usable) { g.def = d; g.circle = at; g.usable = true; }
    }
    if (!g.usable) return;
    g.cfg.countdown = g.def.countdown;
    if (const char* tm = test_mode()) { const std::string m = tm; if (m == "quick" || m == "results") g.def.laps = 1; if (m == "results") g.cfg.results_max = 1e9f; }
    // THE GRID AND THE COURSE: marks of the place package race_track's sidecar (`slot`, `course` - written by
    // vibe_placeauthor from the track's own rules, engine/race_track.h grid_slots and game/race.h course_of). Without
    // the package: those rules themselves.
    g.C = race::course_of(*g.T);
    g.slots.clear();
    if (const places::Place* pl = reg.find("race_track"); pl && pl->has_at) {
        if (const res::Blob side = res::read("pkg:race_track/track.col"); side.ok) {
            std::istringstream cf{ std::string(side.text()) };
            std::string line;
            while (std::getline(cf, line)) {
                race_track::Slot sl; float len = 0.0f, s0 = 0.0f; int gates = 0;
                if (std::sscanf(line.c_str(), "slot %f %f %f %f", &sl.p.x, &sl.p.y, &sl.p.z, &sl.yaw) == 4) { sl.p += pl->at; g.slots.push_back(sl); }
                else if (std::sscanf(line.c_str(), "course %f %f %d", &len, &s0, &gates) == 3 && gates > 0) { g.C.length = len; g.C.start_s = s0; g.C.gates = gates; }
            }
        }
    }
    if (g.slots.empty()) { log::warnf("[minigame] the package race_track's sidecar gives no grid (`slot` lines) - the track's own rule stands in"); g.slots = race_track::grid_slots(*g.T); }
    if (g.slots.size() < size_t(race::kCars)) { g.usable = false; return; }
    for (int i = 0; i < race::kCars; ++i) {
        race_track::Near n;
        race_track::nearest(*g.T, g.slots[size_t(i)].p.x, g.slots[size_t(i)].p.z, 40.0f, n);
        g.slot_s[i] = n.s; g.slot_d[i] = n.d;
    }
    log::infof("[minigame] '%s' (%s): the circle at (%.1f, %.1f), %d laps, %d gates a lap, prizes %s / %s / %s", g.def.name.c_str(), g.def.kind.c_str(),
               double(g.circle.x), double(g.circle.y), g.def.laps, g.C.gates, mg::cash_text(g.def.prize[0]).c_str(), mg::cash_text(g.def.prize[1]).c_str(), mg::cash_text(g.def.prize[2]).c_str());
}

// (on the pit's concrete: the garages' floor and the strip before them - not the lane, which is the ground's dirt)
bool in_pit(glm::vec2 p) { const glm::vec2 q = p - g.pit_at; const float z = glm::dot(q, g.pit_r); return g.pit && std::abs(glm::dot(q, g.pit_f)) < g.pit_hx && z > g.slab_z0 && z < g.slab_z1; }

// THE PIT LANE's point nearest to p within 12 m (its index in pit_line; -1: no pit lane, or p is not by it)
int lane_index(const race_track::Track& T, glm::vec2 p) {
    int best = -1; float bd = 12.0f * 12.0f;
    for (size_t i = 0; i < T.pit_line.size(); ++i) { const glm::vec2 d = glm::vec2(T.pit_line[i].x, T.pit_line[i].z) - p; if (glm::dot(d, d) < bd) { bd = glm::dot(d, d); best = int(i); } }
    return best;
}

// THE RACE'S AREA (Def::leave, 2026-12-08): how far p is beyond the track's edge - 0 on it - or beyond the start
// circle, whichever is nearer (the paddock by the grid is in). The whole line: race_track::nearest answers 64 m at most.
float from_race_area(const race_track::Track& T, glm::vec2 p) {
    float best = 1e18f;
    for (size_t i = 0; i + 1 < T.line.size(); ++i) {
        const glm::vec2 a(T.line[i].x, T.line[i].z), ab = glm::vec2(T.line[i + 1].x, T.line[i + 1].z) - a;
        const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
        const glm::vec2 dv = p - (a + ab * t);
        best = std::min(best, glm::dot(dv, dv));
    }
    const float track = std::max(0.0f, std::sqrt(best) - race_track::half_width(T));
    return std::min(track, std::max(0.0f, glm::distance(p, g.circle) - g.def.radius));
}

// a person walks toward a point; true when there
bool go(Person& P, glm::vec2 to, float v, float dt) {
    const glm::vec2 d = to - xz(P.pos);
    const float L = glm::length(d);
    if (L < 0.25f) { P.speed = 0.0f; if (P.pose == npc::Pose::Walk) P.pose = npc::Pose::Stand; return true; }
    const float st = std::min(L, v * dt);
    P.pos.x += d.x / L * st; P.pos.z += d.y / L * st;
    P.yaw = turn_to(P.yaw, yaw_of(d / L), 6.0f * dt);
    P.speed = v; P.pose = npc::Pose::Walk; P.shown = true;
    return false;
}
}  // namespace

// For the map (ui/ui_map.cpp): where the mini game's circle is, its name, and whether it can be started now.
bool RaceGameCity::minigame_circle(glm::vec2& xz, std::string& name, bool& open_now, int index) const {
    const auto& event=index==0 ? g : standby;
    if (index>1 || !event.usable) return false;
    xz = event.circle; name = event.def.name;
    open_now = g.M.phase == mg::Phase::Idle || g.M.phase == mg::Phase::Armed;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// THE CIRCLE'S RING AND THE PIT are the place package `race_pit` (levels/city/places/race_pit; 2026-12-13): its model, its
// colliders and its lamps are streamed by the one loader (package_stream.cpp). They were built here at every start -
// the ring laid on the ground, the pit piece turned along the pit lane - and that code is now the author's tool
// (tools/place_pkg/author_main.cpp `race_pit`), which writes the piece's frame and the game's spots into the sidecar
// as marks. What stays here is reading those marks: where the piece stands (the level's `at`), which way it lies
// (`frame`), its size (`size`, `slab`, `lane`), and where the people, the crew and the pickup stand (`spot`).
void RaceGameCity::minigame_place() {
    load_defs();
    if (!g.usable) return;
    const places::Place* pl = places::home().find("race_pit");
    const res::Blob col = res::read("pkg:race_pit/pit.col");
    if (!pl || !pl->has_at || !col.ok) { log::warnf("[minigame] the place package race_pit (assets/places/race_pit: pit.col, its place) is not there - the race without its pit (vibe_placeauthor race_pit)"); return; }
    g.pit_at = glm::vec2(pl->at.x, pl->at.z); g.pit_y = pl->at.y;
    bool framed = false;
    std::istringstream cf{ std::string(col.text()) };
    std::string line;
    while (std::getline(cf, line)) {
        std::istringstream ls(line);
        std::string w; ls >> w;
        if (w == "frame") { ls >> g.pit_f.x >> g.pit_f.y; g.pit_r = glm::vec2(-g.pit_f.y, g.pit_f.x); framed = true; }
        else if (w == "size") ls >> g.pit_hx >> g.pit_hz >> g.pit_slab;
        else if (w == "slab") ls >> g.slab_z0 >> g.slab_z1;
        else if (w == "lane") ls >> g.lane_z;
        else if (w == "spot") { RaceGame::Spot s; float x = 0.0f, z = 0.0f; ls >> s.name >> x >> z >> s.yaw; s.p = g.pit_at + glm::vec2(x, z); g.spots.push_back(s); }      // (from `at`, in the world: the tool turned them)
    }
    if (!framed) { log::warnf("[minigame] pkg:race_pit/pit.col has no `frame` line - the race without its pit (vibe_placeauthor race_pit)"); g.spots.clear(); return; }
    g.pit = true;
    // the people's places
    for (int i = 0; i < kRacers; ++i) { char n[16]; std::snprintf(n, sizeof(n), "driver%d", i); if (const RaceGame::Spot* s = spot(n)) { g.people[size_t(i)].home = s->p; g.people[size_t(i)].home_yaw = s->yaw; } }
    for (int i = 0; i < kCrew; ++i) { char n[16]; std::snprintf(n, sizeof(n), "crew%d", i); if (const RaceGame::Spot* s = spot(n)) { g.people[size_t(kRacers + i)].home = s->p; g.people[size_t(kRacers + i)].home_yaw = s->yaw; } }
    for (Person& P : g.people) { P.pos = glm::vec3(P.home.x, 0.0f, P.home.y); P.yaw = P.home_yaw; }
    if (const RaceGame::Spot* s = spot("pickup")) { g.truck.home = s->p; g.truck.home_yaw = s->yaw; g.truck.pos = glm::vec3(s->p.x, 0.0f, s->p.y); g.truck.yaw = s->yaw; }
    log::infof("[minigame] the pit at (%.2f, %.2f), along (%.4f, %.4f): the package race_pit, %zu spots; slab at %.2f m, its concrete %.1f .. %.1f m across", double(g.pit_at.x), double(g.pit_at.y), double(g.pit_f.x), double(g.pit_f.y), g.spots.size(), double(g.pit_y + g.pit_slab), double(g.slab_z0), double(g.slab_z1));
}

namespace {
// What a driver is told about its car.
template <class JS_> race::DriverIn in_of(const JS_& J) {
    race::DriverIn in;
    float half_width,front,rear;
    J.body_box(half_width,front,rear);
    in.half_width=half_width;
    in.nose=-front;
    const glm::mat3 R(J.st.body);
    in.pos = glm::vec3(J.st.body[3]); in.fwd = -R[2]; in.right = R[0]; in.vel = J.st.velocity; in.up_y = R[1].y;
    in.wheels_down = 0; for (int w = 0; w < 4; ++w) in.wheels_down += J.st.wheel_contact[w] ? 1 : 0;
    return in;
}
template <class JS_> race::Solid solid_of(const JS_& J, uint32_t key) {
    race::Solid S;
    float hx, z0, z1; J.body_box(hx, z0, z1);
    S.body = J.st.body; S.lo = glm::vec3(-hx, 0.2f, z0); S.hi = glm::vec3(hx, 1.5f, z1); S.vel = J.st.velocity; S.key = key;
    return S;
}
// The last metres onto a grid slot: straight at it, slowly.
race::DriverOut dock(const RaceCar& c, const race::DriverIn& in, float ahead) {
    race::DriverOut o;
    const race_track::Slot& sl = g.slots[size_t(c.slot)];
    glm::vec2 tp(sl.p.x, sl.p.z);
    if (ahead > 7.0f) { glm::vec2 ad; const glm::vec3 q = race_track::at(*g.T, c.s + 6.0f, &ad); tp = glm::vec2(q.x, q.z) + glm::vec2(-ad.y, ad.x) * g.slot_d[c.slot]; }
    const glm::vec2 to = tp - glm::vec2(in.pos.x, in.pos.z);
    const float tl = glm::length(to);
    const glm::vec2 tn = tl > 1e-3f ? to / tl : glm::vec2(in.fwd.x, in.fwd.z);
    const float err = std::atan2(glm::dot(tn, glm::vec2(in.right.x, in.right.z)), glm::dot(tn, glm::vec2(in.fwd.x, in.fwd.z)));
    const float speed = glm::length(glm::vec2(in.vel.x, in.vel.z));
    const float cap = std::clamp(0.5f * ahead, 1.0f, 7.0f);
    o.steer = std::clamp(err * 2.2f, -1.0f, 1.0f);
    o.throttle = speed < cap ? 0.45f : 0.0f;
    o.brake = speed > cap + 0.7f ? 0.6f : 0.0f;
    return o;
}
}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// AFTER THE DRIVER'S CONTROLS (jeep_tick): the car the physics simulates, when the game has a say in it
#include "car_replay.inl"

// Keep discovery from putting an active solo race's local AI and recovery
// crew into a shared world. Free driving resumes normal matching immediately.
bool RaceGameCity::solo_event_active() const {
    return review.playing || (g.usable && g.M.phase != mg::Phase::Idle);
}

bool RaceGameCity::circuit_driver_controls() const {
    return g.paved && g.player_car>=0 && g.M.phase==mg::Phase::Running;
}

// Called before the player builds the traffic proxies. The field only
// borrows the live simulations until minigame_tick, before any driver
// changes seat, resets, or hands a car back to the pit crew.
cage_car::RaceField* RaceGameCity::prepare_race_field(const void* player) {
    if (!g.usable || !g.g_ok || g.player_car<0 || g.player_car>=g.n ||
        g.car[g.player_car].J!=player ||
        (g.M.phase!=mg::Phase::Running && g.M.phase!=mg::Phase::Countdown &&
         g.M.phase!=mg::Phase::Finished)) return nullptr;
    auto& field=g.field;
    field.begin(player);
    for (auto& c:g.car)
        c.shared=c.J!=player && c.sim && c.who>=0 && c.who<kPeople && field.add(c.J,*c.sim,c.world,&c.motion);
    if (field.count<2) { field.count=0; return nullptr; }
    for (auto& c:g.car) if (c.shared) {
        std::erase_if(c.obstacles,[&](const race::Solid& s) {
            return !s.fixed && s.key<g.car.size() && field.contains(g.car[s.key].J);
        });
        c.world.G=&g.G;
        c.world.solids=c.obstacles.data();
        c.world.n_solids=c.obstacles.size();
        c.world.dt=kStep;
    }
    return &field;
}

void RaceGameCity::minigame_drive(float dt) {
    if (eng.physics_ && eng.jeep_ && eng.jeep_->spawned) eng.physics_->vehicle_track_setup({},0);
    if (g.test_use) { g.test_use = false; eng.jeep_use(true); }      // (a test gets in or out where the key would: after the controls, before the physics)
    if (!g.usable || !g.cars_found || !eng.physics_ || !eng.jeep_ || !eng.jeep_->spawned) return;
    for (int i = 0; i < g.n; ++i) {
        RaceCar& c = g.car[size_t(i)];
        if (c.J != eng.jeep_) continue;
        const bool cooldown=g.paved && g.M.phase==mg::Phase::Finished && i==g.player_car;
        if (g.paved && eng.jeep_->driving && i==g.player_car &&
            (g.M.phase==mg::Phase::Running || g.M.phase==mg::Phase::Countdown || cooldown)) {
            auto setup=c.strategy.tune;
            setup.active=true; setup.limit=g.flags.limit(c.s,g.C.length);
            eng.physics_->vehicle_track_setup(setup,c.slipstream,&g.stint);
            c.strategy.live=g.stint;
        }
        const bool player = eng.jeep_->driving;
        // Keep rolling through the timing line while later starters finish.
        const bool autopilot = player && test_mode() && (g.M.phase==mg::Phase::Running || cooldown) &&
            g.hold_t<=0.f && (g.paved || !c.prog.finished) && g.test_stage!=5;
        // (held: the count, or just put back on the track)
        // The engine voice reads the same pedal the race gives the drivetrain.
        auto drive = [&](float throttle, float steer, float brake, float hand) {
            eng.jeep_->throttle_in = std::abs(throttle);
            eng.physics_->vehicle_input(throttle, steer, brake, hand, dt, std::max(throttle, 0.0f));
        };
        if (player && (g.M.phase == mg::Phase::Countdown || g.hold_t > 0.0f)) { drive(0,0,1,1); return; }
        if (player && test_mode() && !autopilot && c.prog.finished && g.hold_t <= 0.0f) { drive(0,0,.8f,0); return; }
        if (autopilot || (!player && c.who >= 0 && c.who < kPeople && (c.job == Job::Home || c.job == Job::Dock)))
            drive(c.out.throttle, c.out.steer, c.out.brake, c.out.hand);
        return;
    }
}

// Fallback for contact with traffic outside the shared race simulation.
bool RaceGameCity::race_car_impulse(JeepState& J, glm::vec3 impulse, glm::vec3 at, bool blow) {
    for (RaceCar& c : g.car) {
        if (c.J != &J || !c.sim) continue;
        if (!std::isfinite(impulse.x + impulse.y + impulse.z) || glm::dot(impulse, impulse) < 1e-12f) return true;      // (none: only asked whether it is one)
        if (blow) {
            c.sim->local_impulse(impulse, at, 1.4f);
            c.hit_local=glm::vec3(glm::inverse(J.st.body)*glm::vec4(at,1.f));
            c.hit_cool = std::max(c.hit_cool, 0.5f);
        }
        else c.sim->impulse(impulse, at);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------
// AFTER THE PHYSICS: the game
bool RaceGameCity::minigame_use() {
    if (!g.usable || !eng.jeep_ || eng.jeep_->driving || eng.jeep_ride_ >= 0 ||
        g.M.phase != mg::Phase::Idle || g.M.must_leave ||
        (eng.net_ && eng.net_->role()!=net::Role::Solo) || glm::distance(xz(eng.player_.position), g.circle) >= g.def.radius) return false;
    g.start_requested = true;
    return true;
}

void RaceGameCity::minigame_tick(float dt) {
    if (eng.physics_) eng.physics_->vehicle_race_field(nullptr);
    auto& field=g.field;
    if (!field.count) {
        for (auto& c:g.car) c.shared=false;
    } else {
        for (auto& c:g.car) if (c.shared && c.sim) {
            auto& J=*static_cast<JeepState*>(c.J);
            c.previous=J.st;
            c.sim->read_motion(J.st);
        }
        for (size_t i=0;i<field.count;++i) {
            const auto& a=*static_cast<const JeepState*>(field.entries[i].owner);
            const auto& dents=field.entries[i].dents;
            if (eng.cdmg_ && !dents.empty()) if (auto* d=eng.cdmg_->car(a,true))
                if (car_damage::skin_marks(d->st,dents)) ++d->changes;
            for (size_t j=i+1;j<field.count;++j) {
                const auto& hit=field.impacts[i][j];
                if (hit.strongest<=3.f && !hit.bang && !hit.debris && !hit.caution && !hit.severe) continue;
                const auto& b=*static_cast<const JeepState*>(field.entries[j].owner);
                if (log_on() && (hit.bang || hit.caution || hit.severe))
                    log::infof("[race-contact] %zu %s / %zu %s closing %.2f impulse %.1f depth %.4f delta-v %.2f%s%s",
                        i,a.dir.c_str(),j,b.dir.c_str(),hit.closing,hit.impulse,hit.depth,hit.delta_v,
                        hit.bang ? " bang":"",hit.severe ? " severe":hit.caution ? " caution":"");
                if (g.paved && g.M.phase==mg::Phase::Running && (hit.caution || hit.severe)) {
                    race_track::Near n;
                    if (race_track::nearest(*g.T,hit.point.x,hit.point.z,
                                            race_track::half_width(*g.T),n))
                        g.flags.incident(n.s,hit.severe);
                }
                if (!eng.cdmg_) continue;
                // The solver already bent the structure and exchanged
                // momentum. Record surface wear and one sound per pair.
                auto mark=[&](const JeepState& J,glm::vec3 local,glm::vec3 inward) {
                    if (auto* d=eng.cdmg_->car(J,true)) {
                        if (hit.bang) d->last_closing=std::max(d->last_closing,hit.closing);
                        if (car_damage::contact_mark(d->st,local,glm::transpose(glm::mat3(J.st.body))*inward,
                                                     hit.strongest,hit.slip)) ++d->changes;
                    }
                };
                mark(a,hit.local_a,-hit.normal);
                mark(b,hit.local_b,hit.normal);
                if ((hit.bang || hit.slip>1.2f) && eng.cdmg_->bangs.size()<32)
                    eng.cdmg_->bangs.push_back({hit.point,hit.bang ? hit.closing:0.f,hit.slip});
                if (hit.debris && eng.cdmg_->fx_hits.size()<16)
                    eng.cdmg_->fx_hits.push_back({hit.point,-hit.normal,hit.closing});
            }
        }
        field.count=0;
    }
    load_defs();
    select_event(xz(eng.player_.position));
    const bool request = g.start_requested;
    g.start_requested = false;
    if (!g.usable || !eng.jeep_ || dt <= 0.0f || eng.state_ != State::Playing) return;
    auto JS = [](const RaceCar& c) -> JeepState& { return *static_cast<JeepState*>(c.J); };
    const race_track::Track& T = *g.T;
    const glm::vec3 pp = eng.player_.position;
    const float away = glm::distance(xz(pp), g.circle);
    const bool solo = !eng.net_ || eng.net_->role()==net::Role::Solo;
    if (request && g.paved && solo && !g.g_ok && away<g.def.radius && !eng.jeep_->driving)
        g.start_requested=true;
    // Choose Northbank's field when the driver gets in. Keep these cars
    // through qualifying, the race, and the trip back to their own bays.
    const bool choosing=g.paved && g.M.phase==mg::Phase::Armed && eng.jeep_->driving &&
        northbank::entrant(eng.jeep_->cup_bay);
    if (!g.cars_found || (choosing && std::none_of(g.car.begin(),g.car.end(),
            [&](const RaceCar& c){ return c.J==eng.jeep_; }))) {
        if (away > 700.0f && !test_mode()) return;
        const auto bays=northbank::field(choosing ? eng.jeep_->cup_bay:-1);
        std::array<JeepState*,race::fleet> selected{};
        for (int i = 0; i < int(g.car.size()); ++i) {
            for (JeepState* c : eng.jeep_all_) {
                if (!c->posed) continue;
                if (g.paved ? c->cup_bay==bays[i] :
                    banger::is_banger_dir(c->dir) && glm::distance(xz(glm::vec3(c->st.body[3])), xz(g.slots[size_t(i)].p)) < 2.5f) {
                    selected[i]=c; break;
                }
            }
            if (!selected[i]) return;
        }
        for (int i=0;i<int(g.car.size());++i) {
            g.car[i].J=selected[i];
            g.car[i].slot=i;
        }
        g.cars_found = true;
        say("the field is ready");
    }
    // THE GROUND'S GRID for the AI cars, some rows a frame (once)
    if (!g.g_ok && (away < 900.0f || test_mode())) {
        const glm::vec2 lo(T.box.x - 30.0f, T.box.y - 30.0f), hi(T.box.z + 30.0f, T.box.w + 30.0f);
        if (g.g_row == 0) { g.G.org = lo; g.G.cell = 2.0f; g.G.nx = int(std::ceil((hi.x - lo.x) / 2.0f)) + 1; g.G.nz = int(std::ceil((hi.y - lo.y) / 2.0f)) + 1; g.G.h.assign(size_t(g.G.nx) * size_t(g.G.nz), 0.0f); }
        const float wl = eng.rt_.water_level;
        for (int k = 0; k < 6 && g.g_row < g.G.nz; ++k, ++g.g_row)
            for (int i = 0; i < g.G.nx; ++i) g.G.h[size_t(g.g_row) * size_t(g.G.nx) + size_t(i)] = track_ground(lo.x + float(i) * 2.0f, lo.y + float(g.g_row) * 2.0f, wl);
        if (g.g_row >= g.G.nz) {
            g.g_ok = true;
            float worst = 0.0f;
            for (int i = 0; i < g.n; ++i) worst = std::max(worst, std::abs(g.G.at(g.slots[size_t(i)].p.x, g.slots[size_t(i)].p.z) - eng.sys<CarGroundSys>().car_ground(g.slots[size_t(i)].p.x, g.slots[size_t(i)].p.z)));
            say("the ground's grid: %d x %d cells of 2 m; at the grid it is within %.2f m of the ground the driven car has", g.G.nx, g.G.nz, double(worst));
        }
    }
    if (away > 1500.0f && g.M.phase == mg::Phase::Idle && !test_mode()) return;

    // Independent cars also keep their last drawn pose until it is time
    // to drive again. Restore the solver state before measuring the lap.
    for (auto& c:g.car) if (!c.shared && c.sim && c.J && !(c.J==eng.jeep_ && eng.jeep_->spawned)) {
        auto& J=JS(c);
        c.previous=J.st;
        c.sim->read_motion(J.st);
    }

    // ---- where everything is
    auto place_p = [&](Person& P) { const float y = eng.sys<CarGroundSys>().people_ground(P.pos.x, P.pos.z); P.pos.y = in_pit(xz(P.pos)) ? std::max(y, g.pit_y + g.pit_slab) : y; };
    int driven = -1;
    for (int i = 0; i < int(g.car.size()); ++i) {
        RaceCar& c = g.car[size_t(i)];
        if (c.J == eng.jeep_ && eng.jeep_->driving) driven = i;
        const glm::vec3 p(JS(c).st.body[3]);
        race_track::Near nr;
        c.on_line = race_track::nearest(T, p.x, p.z, 80.0f, nr);
        if (c.on_line) { c.s = nr.s; c.d = nr.d; c.along = nr.dir; }
    }
    auto on_slot = [&](const RaceCar& c) {
        if (c.slot < 0) return false;
        const glm::mat3 R(JS(c).st.body);
        return glm::distance(xz(glm::vec3(JS(c).st.body[3])), xz(g.slots[size_t(c.slot)].p)) < 1.5f && R[1].y > 0.9f;
    };
    auto wrecked = [&](const RaceCar& c) {
        const glm::mat3 R(JS(c).st.body);
        bool bad = R[1].y < 0.35f || eng.sys<CarCrashSys>().car_engine_health(JS(c)) < 0.08f || !c.on_line || std::abs(c.d) > race_track::half_width(T) + 6.0f;
        if (eng.cdmg_) if (auto it = eng.cdmg_->cars.find(c.J); it != eng.cdmg_->cars.end() && it->second) bad = bad || it->second->st.burn > 0.05f || it->second->st.exploded || (it->second->st.lost >> car_damage::kWheelBit) != 0;
        return bad;
    };
    bool ready = g.g_ok && solo;
    for (const RaceCar& c : g.car) {
        // (the car the player is getting into, or has just made the physics' own: where it stands, not how)
        const bool his = c.J == eng.jeep_ && (eng.jeep_->driving || eng.sys<CarSeatsSys>().car_entry_busy());
        const bool ok = g.paved ? (JS(c).posed && (!his || glm::distance(xz(glm::vec3(JS(c).st.body[3])), g.circle)<51.f)) :
            his ? (c.slot >= 0 && glm::distance(xz(glm::vec3(JS(c).st.body[3])), xz(g.slots[size_t(c.slot)].p)) < 3.0f) : on_slot(c);
        if (!ok && ready && g.M.phase == mg::Phase::Armed) say("not ready: car %d is %.1f m from its slot, up %.2f", int(&c - g.car.data()), c.slot >= 0 ? double(glm::distance(xz(glm::vec3(JS(c).st.body[3])), xz(g.slots[size_t(c.slot)].p))) : -1.0, double(glm::mat3(JS(c).st.body)[1].y));
        ready = ready && ok;
    }
    const bool on_foot = !eng.jeep_->driving && eng.jeep_ride_ < 0;
    // Keep an occupied grid closed, even to a car that was left there before
    // the race was armed. Never put a starter through a parked vehicle.
    if (g.paved && ready && (g.M.phase==mg::Phase::Armed || request)) {
        for (const auto* other:eng.jeep_all_) if (other->posed &&
            std::none_of(g.car.begin(),g.car.end(),[&](const auto& c){ return c.J==other; })) {
            for (int i=0;i<g.n;++i)
                if (glm::distance(xz(glm::vec3(other->st.body[3])),xz(g.slots[i].p))<6.f) ready=false;
        }
        if (!ready) toast("CLEAR THE STARTING GRID");
    }

    // ---- the phases
    mg::In in;
    in.start_pressed = request || test_mode() != nullptr;
    in.in_circle = on_foot && away < g.def.radius;
    in.nearby = away < (g.paved ? 55.f : 45.f) && !(g.paved && eng.jeep_->driving && (driven<0 || driven>=g.n));
    in.ready = ready;
    in.joined = driven >= 0 && driven<g.n && ready;
    if (g.paved && g.M.phase==mg::Phase::Armed && solo && on_foot &&
        eng.window_ && eng.rebind_action_<0 && !(eng.imgui_initialized_ && ImGui::GetIO().WantTextInput)) {
        auto* w=eng.window_->handle();
        if (pressed(w,GLFW_KEY_F1)) g.weekend.format=race::Format((int(g.weekend.format)+1)%3);
        if (pressed(w,GLFW_KEY_F2)) g.row=(g.row+1)%TrackSetup::rows;
        g.tune.change(g.row,int(pressed(w,GLFW_KEY_F4))-int(pressed(w,GLFW_KEY_F3)));
    }
    if (g.paved && g.M.phase==mg::Phase::Running && eng.window_ && eng.rebind_action_<0 &&
        !(eng.imgui_initialized_ && ImGui::GetIO().WantTextInput)) {
        auto* keys=eng.window_->handle();
        const bool ctrl=glfwGetKey(keys,GLFW_KEY_LEFT_CONTROL)==GLFW_PRESS;
        if (pressed(keys,GLFW_KEY_F10) && !ctrl) g.telemetry=!g.telemetry;
        if (pressed(keys,GLFW_KEY_F11) && !ctrl && !g.service.done && g.service.stopped<=0)
            g.service.job=race::PitStop::Job((int(g.service.job)+1)%4);
    }
    const mg::Phase before = g.M.phase;
    if (before == mg::Phase::Countdown || before == mg::Phase::Running) {
        const bool at_wheel = driven == g.player_car;
        g.out_t = (at_wheel || eng.sys<CarSeatsSys>().car_entry_busy()) ? 0.0f : g.out_t + dt;
        in.left = g.out_t > 6.0f;
        // (gone too far from the race: the machine warns `grace` seconds, then fails it - minigame.h Def::leave)
        const glm::vec3 me = eng.jeep_->driving ? glm::vec3(eng.jeep_->st.body[3]) : pp;
        g.from_area = from_race_area(T, xz(me));
        in.outside = g.from_area > g.def.leave;
    }
    // Include every crossing from the last physics step before awarding prizes.
    if (before == mg::Phase::Running) {
        g.order = race::places(progress(),g.C,g.n);
        const race::Progress& P = g.car[size_t(g.player_car)].prog;
        bool all_ai = true;
        for (int i = 0; i < g.n; ++i) if (i != g.player_car) all_ai = all_ai && g.car[size_t(i)].prog.finished;
        g.all_done_t = all_ai ? g.all_done_t + dt : 0.0f;
        if (P.finished) { in.done = true; in.place = race::place_of(g.order, g.player_car); }
        else if (g.all_done_t > 60.0f) { in.done = true; in.place = -1; }
    }
    if (in.done && !in.left && driven==g.player_car && g.paved && g.weekend.format!=race::Format::Sprint) {
        bool waiting=false;
        for (int i=0;i<g.n;++i) if (i!=driven && !g.car[i].prog.finished) waiting=true;
        g.weekend.wait+=dt;
        if (waiting && g.weekend.wait<30.f) in.done=false;
        else if (g.weekend.qualifying) {
            g.weekend.qualify(progress(),g.order);
            g.weekend.wait=0;
            g.M={}; g.M.phase=mg::Phase::Countdown; g.M.count_left=g.cfg.countdown;
            say("qualifying complete, player starts P%d",g.weekend.slot[driven]+1);
        }
    }
    if (before == mg::Phase::Finished) in.dismissed = driven != g.player_car && !eng.sys<CarSeatsSys>().car_entry_busy();
    if (before == mg::Phase::Resetting) { in.reset_done = true; for (const RaceCar& c : g.car) in.reset_done = in.reset_done && c.job == Job::Done; }
    // (a car left somewhere, or wrecked, with nobody racing: the crew fetches it when the player comes to the circle)
    if (!g.paved && before == mg::Phase::Idle && solo && g.g_ok && !ready && driven < 0 && away < 60.0f) { g.M.phase = mg::Phase::Resetting; g.M.t = 0.0f; }
    mg::Out out = g.M.phase == before ? g.M.step(in, g.def, g.cfg, dt) : mg::Out{};
    if (g.M.phase != before) { out.entered = true; say("%s -> %s (frame %d)", mg::phase_name(before), mg::phase_name(g.M.phase), int(eng.frame_number_)); }
    if (out.warn >= 0.0f && (g.warn < 0.0f || int(std::ceil(out.warn)) != int(std::ceil(g.warn)))) say("outside the race's area: %.0f m beyond it (leave %.0f m) - %d s to come back", double(g.from_area), double(g.def.leave), int(std::ceil(out.warn)));
    g.warn = out.warn;
    if (log_on() && (g.M.phase == mg::Phase::Countdown || (g.M.phase == mg::Phase::Running && g.race_t < 6.0f)) && eng.frame_number_ % 20 == 0)
        for (int i = 0; i < g.n; ++i) { const JeepState& J = JS(g.car[size_t(i)]); say("  car %d%s at (%.1f, %.1f, %.1f) up %.2f speed %.1f who %d sim %d", i, &J == eng.jeep_ ? " (physics)" : "", double(J.st.body[3].x), double(J.st.body[3].y), double(J.st.body[3].z), double(glm::mat3(J.st.body)[1].y), double(glm::length(J.st.velocity)), g.car[size_t(i)].who, g.car[size_t(i)].sim ? 1 : 0); }
    const glm::vec3 circle3(g.circle.x, eng.sys<CarGroundSys>().people_ground(g.circle.x, g.circle.y) + 1.5f, g.circle.y);
    auto beep = [&](float vol) { if (eng.audio_ && eng.world_sound_) eng.world_sound_->play_at(ClipID::Beep, eng.jeep_->driving ? glm::vec3(eng.jeep_->st.body[3]) + glm::vec3(0.0f, 1.0f, 0.0f) : circle3, vol, 0.0f, 0.0f); };
    if (out.beep > 0) { g.lights = int(std::ceil(g.cfg.countdown)) - out.beep + 1; beep(0.7f); }

    auto take_wheel = [&](RaceCar& c, int who) {
        c.who = who;
        if (c.J != eng.jeep_ || !eng.jeep_->spawned) { JS(c).net_owner = kFakeOwner; JS(c).net_driven = true; }
        if (who >= 0 && who < kPeople) { g.people[size_t(who)].car = int(&c - g.car.data()); g.people[size_t(who)].shown = true; }
    };
    auto leave_wheel = [&](RaceCar& c) {
        if (c.who >= 0 && c.who < kPeople) {
            Person& P = g.people[size_t(c.who)];
            const glm::vec3 o = glm::vec3(JS(c).st.body * glm::vec4(JS(c).exit_left, 1.0f));
            P.car = -1; P.pos = o; P.pose = npc::Pose::Stand; P.shown = true;
        }
        c.who = -1;
        if (c.sim && !(c.J == eng.jeep_ && eng.jeep_->spawned)) { JeepState& J = JS(c); J.body_prev = J.st.body; eng.sys<CarSeatsSys>().jeep_place(J, J.st, 0.0f); }      // (standing from now on: drawn as standing - no motion left in its last frame's parts)
        c.sim.reset();
        if (JS(c).net_owner == kFakeOwner) { JS(c).net_owner = 0; JS(c).net_driven = false; }
    };
    auto place_cup_vehicle = [&](JeepState& J,glm::vec2 p,float yaw) {
        const glm::vec3 pos(p.x,eng.sys<CarGroundSys>().car_ground(p.x,p.y)+.22f,p.y);
        eng.sys<CarCrashSys>().car_damage_reset(J);
        if (&J==eng.jeep_ && J.spawned) {
            eng.physics_->vehicle_service();
            eng.physics_->vehicle_teleport(pos,-yaw);
            eng.physics_->vehicle_state(J.st);
            J.body_prev=J.st.body;
            J.patch_valid=false;
            J.patch_centre=J.obst_centre=glm::vec2(1e9f);
        } else eng.sys<CarGroundSys>().car_settle(J,pos,-yaw);
    };
    auto place_cup_car = [&](RaceCar& c,glm::vec2 p,float yaw) {
        place_cup_vehicle(JS(c),p,yaw);
        c.jumped=true; c.hit_cool=0.f;
    };
    auto park_vehicle = [&](JeepState& J) {
        const int bay=J.cup_bay;
        const auto p=g.garage[0]-northbank::garage(0)+northbank::garage(bay);
        if ((&J==eng.jeep_ && (eng.jeep_->driving || eng.sys<CarSeatsSys>().car_entry_busy())) || glm::distance(xz(pp),p)<=3.f) return;
        for (auto* other:eng.jeep_all_) if (other!=&J && other->posed &&
            glm::distance(xz(glm::vec3(other->st.body[3])),p)<5.5f) return;
        place_cup_vehicle(J,p,northbank::garage_yaw(bay));
        for (auto& c:g.car) if (c.J==&J) { c.jumped=true; c.hit_cool=0.f; }
    };
    auto park_cup = [&](int i) { park_vehicle(JS(g.car[i])); };
    auto start_reset = [&]() {
        if (g.paved) {
            for (int i=0;i<int(g.car.size());++i) {
                RaceCar& c=g.car[i];
                leave_wheel(c);
                c.slot=i; c.job=Job::Done;
                park_cup(i);
            }
            for (auto& person:g.people) person.shown=false;
            return;
        }
        for (RaceCar& c : g.car) {
            if (c.job != Job::None) continue;            // (on its cool-down lap, or back already)
            c.job_t = c.wait_t = 0.0f;
            if (on_slot(c) && glm::length(JS(c).st.velocity) < 0.5f) { c.job = Job::Check; if (c.who >= 0 && c.who < kPeople) leave_wheel(c); c.who = -1; continue; }
            c.slot = -1;
            c.job = (c.who >= 0 && c.who < kPeople) ? Job::Home : Job::Fetch;
            c.drv.put_back(0.0f);
        }
        for (int k = 0; k < kCrew; ++k) g.people[size_t(kRacers + k)].task = -1;
        say("the crew resets the cars: %s %s %s %s", job_name(g.car[0].job), job_name(g.car[1].job), job_name(g.car[2].job), job_name(g.car[3].job));
    };

    if (out.entered) switch (g.M.phase) {
    case mg::Phase::Armed:
        if (g.paved) {
            g.def.laps=g.laps;
            // Cars may have been left out on a previous visit. Only recall
            // unoccupied entries, and only on an explicit request to race.
            for (auto* car:eng.jeep_all_) if (car->cup_bay>=0 && car->posed) park_vehicle(*car);
        }
        break;
    case mg::Phase::Countdown: {
        g.service={}; g.flags={}; g.toast_t=0;
        g.stint={}; g.trace={};
        if (g.paved) {
            if (before!=mg::Phase::Running) g.weekend.begin();
            g.def.laps=g.weekend.qualifying ? 1:g.laps;
            auto& pace=g.car[g.n];
            if (pace.who>=0) { leave_wheel(pace); park_cup(g.n); g.people[5].shown=false; }
        }
        g.player_car = driven; g.out_t = 0.0f; g.have_result = false; g.lights = 1;
        int r = 0;
        for (int i = 0; i < g.n; ++i) {
            RaceCar& c = g.car[size_t(i)];
            if (g.paved) {
                if (c.who>=0) leave_wheel(c);
                const int slot=g.weekend.slot[i];
                c.slot=slot;
                const auto& J=JS(c);
                say("Northbank P%d: %s #%d, %.0f kg",slot+1,J.dir.c_str(),
                    northbank::entries[J.cup_bay].number,double(J.tune.mass));
                // Keep the kerb test clear of traffic while everyone
                // still crosses the timing line from behind at the start.
                const float back=i!=driven && north_test() && std::string_view(test_mode())=="northbank-kerb" ? 55.f:0.f;
                const auto grid_pos=xz(g.slots[slot].p)-glm::vec2(back,0.f);
                place_cup_car(c,grid_pos,g.slots[slot].yaw);
                c.s=g.slot_s[slot]-back; c.d=g.slot_d[slot]; c.on_line=true;
                c.slipstream=c.stopped=0; c.velocity={};
                c.strategy.start(i==driven ? g.tune:TrackSetup{},i==driven ? -1:i,eng.env_ ? eng.env_->wet:0.f);
            }
            c.prog = race::Progress{}; c.drv = race::Driver{}; c.job = Job::None; c.out = race::DriverOut{}; c.out.brake = 1.0f;
            if (i == driven) { c.who = 100; c.tune = g.n-1; continue; }
            c.tune = r; c.who = -1;
            if (g.paved) take_wheel(c,r);
            else g.people[size_t(r)].task = i;            // (the driver walks to it: below)
            ++r;
        }
        g.auto_drv = race::Driver{};
        say("the player sits in car %d: the count begins", driven);
        break;
    }
    case mg::Phase::Running:
        g.race_t = 0.0f; g.go_t = 0.0f; g.all_done_t = 0.0f; g.flip_t = 0.0f; g.lights = 99; beep(1.0f);
        for (RaceCar& c : g.car) c.slot = -1;        // (the grid is given out anew as they come back)
        say("GO");
        break;
    case mg::Phase::Finished: {
        g.have_result = true; g.result = g.order;
        for (int i = 0; i < g.n; ++i) { const race::Progress& P = g.car[size_t(i)].prog; g.res_fin[size_t(i)] = P.finished; g.res_time[size_t(i)] = P.finish_t; g.res_best[size_t(i)] = P.best_lap; }
        if (g.paved) {
            race::Order drivers{}; int count=0;
            for (int i:g.order) if (g.car[i].prog.finished) drivers[count++]=g.car[i].tune;
            g.weekend.score(drivers,count);
            g.flags={};
        }
        if (out.pay > 0) { player_cash() += out.pay; g.pay_t = 6.0f; }
        log::infof("[race] THE RESULT: the player %s, wins %s (cash %s)", g.M.place >= 0 ? race::place_name(g.M.place) : "did not finish", mg::cash_text(out.pay).c_str(), mg::cash_text(player_cash()).c_str());
        for (int k = 0; k < g.n; ++k) {
            const int i = g.order[size_t(k)]; const race::Progress& P = g.car[size_t(i)].prog;
            log::infof("[race]   %s %-6s %s  laps %d  best %s  put back %d x", race::place_name(k), who_name(i), P.finished ? race::time_text(P.finish_t).c_str() : "still out", P.lap, race::time_text(P.best_lap).c_str(), P.resets);
        }
        break;
    }
    case mg::Phase::Resetting:
        if (out.failed) { g.fail_t = 7.0f; g.toast_t = 0.0f; log::infof("[race] FAILED: the player left the race's area (%.0f m beyond it for %.0f s)", double(g.from_area), double(g.def.grace)); }
        else if (out.aborted) { toast("RACE ABANDONED", 4.0f); say("abandoned"); }
        for (int r = 0; r < kRacers; ++r) g.people[size_t(r)].task = -1;
        start_reset();
        break;
    case mg::Phase::Idle:
        for (RaceCar& c : g.car) { c.job = Job::None; c.who = -1; }
        if (g.paved) g.cars_found=false;
        g.player_car = -1;
        say("ready for a new race");
        break;
    default: break;
    }
    g.hold_t = std::max(0.0f, g.hold_t - dt);
    g.toast_t = std::max(0.0f, g.toast_t - dt); g.pay_t = std::max(0.0f, g.pay_t - dt); g.fail_t = std::max(0.0f, g.fail_t - dt);
    if (g.paved && (g.M.phase==mg::Phase::Running || g.M.phase==mg::Phase::Finished)) {
        auto& control=g.flags;
        control.step(dt);
        if (g.M.phase==mg::Phase::Running && g.race_t>4) {
            for (int i=0;i<g.n;++i) {
                auto& c=g.car[i]; const auto& J=JS(c);
                const bool on=c.on_line && std::abs(c.d)<race_track::half_width(T) && !c.prog.finished;
                const float speed=glm::length(J.st.velocity);
                c.stopped=on && speed<2 ? c.stopped+dt:0;
                const float impact=glm::length(c.velocity-J.st.velocity);
                if (on && !c.jumped && ((impact>5 && glm::length(c.velocity)>speed+2) ||
                    (c.stopped>=3 && c.stopped-dt<3) || J.st.body[1].y<.3f)) {
                    control.incident(c.s,impact>11 || J.st.body[1].y<.3f || c.stopped>=3);
                }
                c.velocity=J.st.velocity;
                if (i==g.player_car) c.jumped=false;
            }
            if (north_test() && std::string_view(test_mode())=="northbank-safety" && g.race_t>=10 && g.race_t-dt<10)
                control.incident(g.car[g.order[0]].s,true);
        }
        auto& pace=g.car[g.n];
        if (control.safety>0 && pace.who<0 && driven!=g.n) {
            glm::vec2 dir;
            const float s=race::wrap(g.car[g.order[0]].s+65,T.length);
            auto at=xz(race_track::at(T,s,&dir));
            bool clear=true;
            for (auto* other:eng.jeep_all_) if (other->posed && glm::distance(at,xz(glm::vec3(other->st.body[3])))<18) clear=false;
            if (clear) {
                place_cup_car(pace,at,yaw_of(dir));
                pace.slot=-1; pace.drv={}; pace.s=s; pace.d=0; pace.on_line=true; pace.tune=3;
                pace.job=Job::None; take_wheel(pace,5); say("safety car deployed");
            }
        } else if (control.safety<=0 && pace.who>=0) {
            leave_wheel(pace); park_cup(g.n); g.people[5].shown=false; say("safety car in");
        }
    }
    if (g.M.phase == mg::Phase::Running) { g.race_t += dt; g.go_t += dt; }
    const bool racing = g.M.phase == mg::Phase::Running || g.M.phase == mg::Phase::Finished;

    // ---- THE DRIVERS before the start: to the grid when the circle is armed, into the cars during the count
    if (!g.paved) for (int r = 0; r < kRacers; ++r) {
        Person& P = g.people[size_t(r)];
        if (P.car >= 0) continue;
        if (g.M.phase == mg::Phase::Countdown && P.task >= 0) {
            RaceCar& c = g.car[size_t(P.task)];
            const glm::vec2 door = xz(glm::vec3(JS(c).st.body * glm::vec4(JS(c).exit_left, 1.0f)));
            if (go(P, door, 3.2f, dt) || g.M.count_left < 0.8f) { take_wheel(c, r); P.task = -1; }
        } else if (g.M.phase == mg::Phase::Armed) {
            const glm::vec2 f = dir_of(g.slots[1].yaw), rt(-f.y, f.x);
            if (go(P, xz(g.slots[1].p) + rt * 3.3f - f * (2.0f + 2.2f * float(r)), 1.6f, dt)) P.yaw = turn_to(P.yaw, yaw_of(-rt), 4.0f * dt);
        } else if (go(P, P.home, 1.6f, dt)) P.yaw = turn_to(P.yaw, P.home_yaw, 4.0f * dt);
        place_p(P);
    }

    // ---- THE CARS: what each one's driver wants, and the ones with their own physics stepped
    if (g.M.phase == mg::Phase::Finished && (!g.paved || g.weekend.format!=race::Format::Championship)) {        // (the board follows the ones still out)
        g.order = race::places(progress(),g.C,g.n);
        g.result = g.order;
        for (int i = 0; i < g.n; ++i) { const race::Progress& P = g.car[size_t(i)].prog; g.res_fin[size_t(i)] = P.finished; g.res_time[size_t(i)] = P.finish_t; g.res_best[size_t(i)] = P.best_lap; }
    }
    std::array<race::Solid, race::fleet> solid;
    std::array<race::Other, race::fleet> where;
    for (int i = 0; i < int(g.car.size()); ++i) {
        const RaceCar& c = g.car[size_t(i)];
        solid[size_t(i)] = solid_of(JS(c), uint32_t(i));
        where[size_t(i)] = race::observe(c.s, c.on_line ? c.d : 99.f, c.along, solid[size_t(i)]);
    }
    if (g.paved && racing) g.asphalt.clock+=dt;
    if (g.paved && racing) for (int i=0;i<g.n;++i) {
        auto& c=g.car[i]; c.slipstream=0;
        float behind=1000.f;
        for (int j=0;j<g.n;++j) if (i!=j && c.on_line) {
            c.slipstream=std::max(c.slipstream,race::wake(c.s,c.d,T.length,where[j]));
            if (g.car[j].on_line && where[j].speed>where[i].speed+.6f)
                behind=std::min(behind,race::wrap(c.s-where[j].s,T.length));
        }
        auto& strategy=c.strategy;
        const float rain=eng.env_ ? eng.env_->rain:0.f;
        const float wet=eng.env_ ? std::clamp(std::max(eng.env_->wet,1.5f*rain),0.f,1.f):0.f;
        const auto velocity=solid[size_t(i)].vel;
        const float speed=glm::length(glm::vec2(velocity.x,velocity.z));
        float slip=0;
        for (const auto& tyre:strategy.live.tyre) slip+=.25f*tyre.slip;
        if (c.on_line && std::abs(c.d)<7.f)
            g.asphalt.pass(strategy.tune,race::wrap(c.s,T.length)/T.length,c.d,speed*dt,slip,rain);
        else strategy.tune.rubber=strategy.tune.dry=strategy.tune.marbles=0;
        if (g.M.phase==mg::Phase::Running)
            strategy.run(dt,c.prog.total_t,speed,wet,behind,i==g.player_car ? -1:i);
    }
    const float hw = race_track::half_width(T);
    auto driver_input=[&](const JeepState& J,int i) {
        auto in=in_of(J);
        if (g.paved) in.caution_limit=i==g.n ? 21.f:g.flags.limit(g.car[i].s,T.length);
        in.cooling_down=g.paved && racing && g.car[i].prog.finished;
        if (eng.cdmg_) if (auto* damage=eng.cdmg_->car(J,false))
            in.wheel_damage=car_damage::driving_damage(damage->st);
        return in;
    };
    auto put_on_track = [&](RaceCar& c, float s, float d, const char* why) {
        glm::vec2 dir; glm::vec3 p = race_track::at(T, s, &dir);
        d = std::clamp(d, -(hw - 1.6f), hw - 1.6f);
        p.x += -dir.y * d; p.z += dir.x * d;
        // (not into another car: further back until there is room)
        for (int tries = 0; tries < 12; ++tries) {
            bool clear = true;
            for (const RaceCar& o : g.car) if (&o != &c && glm::distance(xz(glm::vec3(JS(o).st.body[3])), xz(p)) < 6.5f) clear = false;
            if (clear) break;
            s = race::wrap(s - 7.0f, T.length); p = race_track::at(T, s, &dir); p.x += -dir.y * d; p.z += dir.x * d;
        }
        const float yaw = yaw_of(dir);
        if (c.J == eng.jeep_ && eng.jeep_->spawned) { p.y = eng.sys<CarGroundSys>().car_ground(p.x, p.z) + 0.35f; eng.physics_->vehicle_teleport(p, -yaw); }
        else if (c.sim) { p.y = g.G.at(p.x, p.z) + 0.25f; c.sim->teleport(glm::rotate(glm::translate(glm::mat4(1.0f), p), -yaw, glm::vec3(0, 1, 0))); c.jumped = true; }
        else eng.sys<CarGroundSys>().car_settle(JS(c), glm::vec3(p.x, 0.0f, p.z), -yaw);
        ++c.prog.resets;
        say("%s put back on the track at %.0f m (%s)", who_name(int(&c - g.car.data())), double(race::wrap(s - g.C.start_s, T.length)), why);
    };
    vibe::fn_part([&] {
    for (int i = 0; i < int(g.car.size()); ++i) {
        RaceCar& c = g.car[size_t(i)];
        JeepState& J = JS(c);
        const bool phys = &J == eng.jeep_ && J.spawned;
        const bool player = &J == eng.jeep_ && J.driving;
        const float timing_d=g.paved ? race::timing_offset(T,c.s,c.d) : c.d;
        if (player && g.paved && racing && log_on() && eng.frame_number_%60==0) {
            const glm::vec3 p(J.st.body[3]);
            say("%s lap %d gate %d at (%.1f %.2f %.1f) track %.2f patch (%.0f %.0f) speed %.1f disc %.1f C",
                northbank::is_formula(J.dir) ? "Formula":"GT",c.prog.lap,c.prog.next_gate,
                p.x,p.y,p.z,eng.sys<CarGroundSys>().car_ground(p.x,p.z),J.patch_centre.x,J.patch_centre.y,
                glm::length(J.st.velocity),eng.physics_->vehicle_hottest_disc());
        }
        if (player && c.who != 100 && c.who >= 0) leave_wheel(c);        // (the player took a car somebody of the crew sat in)
        // the player's race: laps, and back on his wheels when he lies on his roof
        if (i == g.player_car && g.M.phase == mg::Phase::Running) {
            if (g.paved) {
                const glm::vec2 apron=xz(glm::vec3(J.st.body[3]))-g.garage[0];
                const bool box=player && apron.x>=-16.f && apron.x<=120.f && std::abs(apron.y)<3.5f &&
                    J.st.body[1].y>.85f && std::abs(J.st.body[3].y-g.pit_y)<1.5f;
                auto& pit=g.service;
                auto& fuel=c.strategy.tune.fuel;
                const float speed=glm::length(xz(J.st.velocity));
                auto* damage=eng.cdmg_ ? eng.cdmg_->car(J,false):nullptr;
                float bent=damage ? car_damage::max_displacement(damage->st.cage):0.f;
                if (damage) for (int w=0;w<4;++w)
                    bent=std::max(bent,car_damage::wheel_fault(damage->st,w).severity);
                const float health=eng.sys<CarCrashSys>().car_engine_health(J);
                const float mechanical=damage ? damage->running_gear.repair_need():0.f;
                pit.plan(g.tune.tank-fuel,std::max({1-health,mechanical,bent,g.stint.nose,g.stint.tail,g.stint.floor}));
                const bool ready=pit.step(box,speed,dt);
                if (!pit.rubber_done && pit.rubber_time()>0 && pit.stopped>=pit.rubber_time()) {
                    eng.physics_->vehicle_tyre_service();
                    if (damage) {
                        damage->st.flat=0;
                        for (auto& h:damage->st.history) h.replace_tyre(g.tune.psi/30.f);
                        ++damage->st.gen;
                    }
                    pit.rubber_done=true;
                }
                if (!pit.fuel_done && pit.fuel_time>0 && pit.stopped>=pit.fuel_time) {
                    fuel=g.tune.tank; pit.fuel_done=true;
                }
                if (ready) {
                    if (pit.job==race::PitStop::Full || pit.job==race::PitStop::Repair) {
                        WheelHistory saved[4]{};
                        const bool full=pit.job==race::PitStop::Full;
                        const auto flat=damage && !full ? damage->st.flat:0;
                        if (damage) for (int w=0;w<4;++w)
                            saved[w]=car_damage::repaired_wheel(damage->st.history[w],full,g.tune.psi);
                        eng.sys<CarCrashSys>().car_damage_reset(J);
                        if (damage) {
                            damage->st.flat=uint8_t(flat);
                            std::copy(saved,saved+4,damage->st.history);
                        }
                        eng.physics_->vehicle_service();
                        eng.physics_->vehicle_state(J.st);
                        J.body_prev=J.st.body;
                    }
                    toast("SERVICE COMPLETE",1.5f);
                }
                g.trace.sample(c.prog.lap,c.prog.last_lap,c.prog.rel/g.C.length,
                    {c.prog.lap_t,3.6f*speed,J.throttle_in,J.brake_in},
                    c.prog.started && !c.prog.missed && !c.prog.wrong_way);
            }
            if (race::advance(c.prog, g.C, c.s, timing_d, c.on_line, dt, g.def.laps)) {
                say("YOU: lap %d in %s%s", c.prog.lap, race::time_text(c.prog.last_lap).c_str(), c.prog.finished ? " - finished" : "");
                toast(c.prog.finished ? "FINISH" : c.prog.lap == g.def.laps - 1 ? "FINAL LAP" : ("LAP " + std::to_string(c.prog.lap + 1)), 2.5f);
            }
            const glm::mat3 R(J.st.body);
            g.flip_t = (player && R[1].y < 0.35f) ? g.flip_t + dt : 0.0f;
            if (g.flip_t > 4.0f) { g.flip_t = 0.0f; put_on_track(c, race::wrap(c.s - 6.0f, T.length), c.d, "on its roof"); g.hold_t = 2.0f; toast("BACK ON TRACK", 2.0f); }
        }
        if (i==g.player_car && (g.M.phase==mg::Phase::Running || (g.paved && g.M.phase==mg::Phase::Finished))) {
            if (player && test_mode() && g.test_stage != 5 && g.hold_t<=0 && g.service.stopped>0 && !g.service.done)
                c.out={0.f,0.f,1.f,1.f};
            else if (player && test_mode() && g.test_stage != 5 && g.hold_t<=0) {
                std::vector<race::Other> others;
                for (int j = 0; j < int(g.car.size()); ++j) if (j != i) others.push_back(where[size_t(j)]);
                race::DriverTune you{ "YOU", 0.560f, 0.40f, 0.2f, 0.4f, { 1.0f, 1.0f, 1.0f } };
                if (g.paved && std::string_view(test_mode())=="northbank-gravel") {
                    // Enter from the tarmac, cross both edges of the verge,
                    // then coast to rest. Only the initial state is staged.
                    glm::vec2 along;
                    if (!g.test_shot[7]) {
                        auto p=race_track::at(T,460.f,&along);
                        p+=glm::vec3(-along.y,0,along.x)*4.f;
                        p.y=eng.sys<CarGroundSys>().car_ground(p.x,p.z)+.16f;
                        along=glm::normalize(along+.21f*glm::vec2(-along.y,along.x));
                        eng.physics_->vehicle_teleport(p,-yaw_of(along));
                        eng.physics_->vehicle_push(glm::vec3(along.x,0,along.y)*J.tune.mass*19.f);
                        g.test_shot[7]=true;
                        c.out={};
                    } else {
                        const auto ahead=race_track::at(T,c.s+12.f,&along);
                        const auto to=xz(ahead)+10.8f*glm::vec2(-along.y,along.x)-xz(glm::vec3(J.st.body[3]));
                        const float angle=std::atan2(glm::dot(to,xz(glm::vec3(J.st.body[0]))),
                                                    glm::dot(to,-xz(glm::vec3(J.st.body[2]))));
                        c.out={0.f,std::clamp(angle*2.2f,-1.f,1.f),c.s>512.f ? .6f:0.f,0.f};
                        if (log_on() && eng.frame_number_%15==0) {
                            int wheels=0;
                            for (int w=0;w<4;++w) {
                                const glm::vec3 p(J.st.wheel[w][3]);
                                if (J.st.wheel_contact[w] && northbank::gravel_at(p.x,p.z)>.5f) ++wheels;
                            }
                            say("gravel s %.1f d %.2f wheels %d speed %.2f grip %.2f drag %.2f",
                                c.s,c.d,wheels,glm::length(J.st.velocity),J.surf_grip[0],J.surf_drag[0]);
                        }
                    }
                    continue;
                }
                if (g.paved && std::string_view(test_mode())=="northbank-kerb") {
                    if (c.s>180.f && c.s<790.f) you.line=-4.85f;
                    else if (c.s>=790.f && c.s<1170.f) you.line=4.85f;
                    if (log_on() && eng.frame_number_%6==0) {
                        const auto* d=eng.cdmg_ ? eng.cdmg_->car(J,false):nullptr;
                        float lift=0, strut=0;
                        for (int w=0;w<4;++w) {
                            northbank::Surface strip;
                            const auto p=glm::vec3(J.st.wheel[w][3]);
                            if (northbank::surface_at(p.x,p.z,strip))
                                lift=std::max(lift,strip.lift);
                            if (d) strut=std::max(strut,d->st.history[w].strut);
                        }
                        say("kerb s %.1f d %.2f lift %.0f mm speed %.1f engine %.3f strut %.3f gear loss %.3f crush %.1f mm lost %x",
                            c.s,c.d,lift*1000.f,glm::length(J.st.velocity),eng.sys<CarCrashSys>().car_engine_health(J),strut,
                            d ? car_damage::driving_damage(d->st):0.f,
                            d ? 1000.f*car_damage::max_displacement(d->st.cage):0.f,d ? unsigned(d->st.lost):0u);
                    }
                }
                c.out = race::drive(g.auto_drv, T, you, driver_input(J,i), others, (g.paved ? 1.f:kDirtGrip)*kGravity, 1.0f, dt,g.paved);
                if (g.auto_drv.wants_reset) { put_on_track(c, race::put_back_s(g.auto_drv, T), 0.0f, "the autopilot asked"); g.auto_drv.put_back(0.0f); g.hold_t = 2.0f; }
            }
        }
        if (c.who < 0 || c.who >= kPeople) continue;
        // ---- somebody of this file has the wheel
        if (phys && c.sim) c.sim.reset();
        if (!phys && !c.sim && g.g_ok) {
            cage_car::Params P;
            P.d = J.tune; P.nodes = J.tune.cage_nodes; P.beams = J.tune.cage_beams; P.chassis_k = J.tune.chassis_k; P.chassis_damp = J.tune.chassis_damp;
            glm::vec3 p(J.st.body[3]); const glm::vec3 f = -glm::vec3(J.st.body[2]);
            p.y = g.G.at(p.x, p.z) + 0.25f;
            c.sim = std::make_unique<cage_car::Car>();
            c.shared=false;
            c.sim->init(P, glm::rotate(glm::translate(glm::mat4(1.0f), p), -yaw_of(glm::vec2(f.x, f.z)), glm::vec3(0, 1, 0)));
            // A driver change must leave the collision surface where the
            // preceding driver crushed it. Service clears the saved shape.
            if (eng.cdmg_) if (auto* d=eng.cdmg_->car(J,false); d && car_damage::max_displacement(d->st.cage)>1e-5f) {
                std::vector<float> rest;
                for (const auto& beam:d->st.cage.beams) rest.push_back(beam.rest);
                c.sim->set_shape(rest,d->st.cage.pos);
            }
            c.acc = 0.0f; c.jumped = true;
            J.net_owner = kFakeOwner; J.net_driven = true;
        }
        if (!phys && !c.sim) continue;
        std::vector<race::Other> others;
        std::vector<race::Solid> walls;
        for (int j = 0; j < int(g.car.size()); ++j) if (j != i) { others.push_back(where[size_t(j)]); walls.push_back(solid[size_t(j)]); }
        const auto din=driver_input(J,i);
        if (g.truck.phase != 0) {        // (the crew's pickup on the track: a car as any other to them)
            race_track::Near tn;
            race::Solid S; S.body = glm::rotate(glm::translate(glm::mat4(1.0f), g.truck.pos), -g.truck.yaw, glm::vec3(0, 1, 0)); S.lo = glm::vec3(-1.0f, 0.2f, -2.7f); S.hi = glm::vec3(1.0f, 1.8f, 2.7f);
            const glm::vec2 tv = dir_of(g.truck.yaw) * g.truck.speed; S.vel = glm::vec3(tv.x, 0.0f, tv.y); S.key = 9;
            if (race_track::nearest(T, g.truck.pos.x, g.truck.pos.z, 30.0f, tn))
                others.push_back(race::observe(tn.s,tn.d,tn.dir,S));
            walls.push_back(S);
        }
        const float speed = glm::length(glm::vec2(din.vel.x, din.vel.z));
        race::DriverOut o; o.brake = 1.0f; o.hand = 1.0f;
        const bool race_on = racing && g.M.phase != mg::Phase::Countdown && !c.prog.finished && c.job == Job::None;
        const bool disabled=race_on && eng.sys<CarCrashSys>().car_engine_health(J)<.08f;
        const bool slowing=c.drv.slowing_for_repair(disabled,glm::length(din.vel),dt,o);
        if (race_on) {
            // RACING. A light rubber band on the player; put back with time lost when it asks.
            const float lead = c.prog.score(g.C) - g.car[size_t(g.player_car)].prog.score(g.C);
            auto driver=race::driver_tune(c.tune);
            if (g.paved && din.wheel_damage<=.45f && c.drv.pass_left<=0 && g.flags.yellow<=0 && g.flags.safety<=0)
                driver.line+=c.strategy.defence;
            if (!disabled)
                o = race::drive(c.drv,T,driver,din,others,(g.paved ? 1.f:kDirtGrip)*kGravity,
                                g.paved ? c.strategy.speed_factor : race::rubber_band(lead),dt,g.paved);
            if (i<g.n && race::advance(c.prog, g.C, c.s, timing_d, c.on_line, dt, g.def.laps)) {
                say("%s: lap %d in %s%s", who_name(i), c.prog.lap, race::time_text(c.prog.last_lap).c_str(), c.prog.finished ? " - finished" : "");
                if (c.prog.finished) { c.job = Job::Home; c.slot = -1; }      // (its cool-down lap, round to the grid)
            }
        } else if (din.cooling_down) {
            // Cars behind can still be racing. Continue on the circuit
            // until the results close and the crew recalls the field.
            o=race::drive(c.drv,T,race::driver_tune(c.tune),din,others,kGravity,c.strategy.speed_factor,dt,true);
        } else if (c.job == Job::Home || c.job == Job::Dock) {
            if (c.job == Job::Home) {
                static const race::DriverTune easy{ "CREW", 0.50f, 0.36f, 0.0f, 0.2f, { 1.0f, 1.0f, 1.0f } };
                o = race::drive(c.drv, T, c.who < kRacers ? race::driver_tune(c.tune) : easy, din, others, kDirtGrip * kGravity, 0.86f, dt);
                // (the grid ahead: the first free slot is this car's - who comes first stands in front)
                bool used[race::grid]{};
                for (const RaceCar& q : g.car) if (q.slot >= 0) used[q.slot] = true;
                int want = 0; while (want < g.n - 1 && used[want]) ++want;
                const float ahead = race::wrap(g.slot_s[want] - c.s, T.length);
                if (c.on_line && ahead < 32.0f && ahead > 4.0f && !c.drv.wants_reset) { c.slot = want; c.job = Job::Dock; c.wait_t = 0.0f; say("%s's car comes in to slot %d", who_name(i), want + 1); }
            }
            if (c.job == Job::Dock) {
                float ahead = race::wrap(g.slot_s[c.slot] - c.s, T.length);
                if (ahead > 0.5f * T.length) ahead -= T.length;
                o = dock(c, din, ahead);
                // (somebody or something in the way: wait)
                bool blocked = false;
                auto in_way = [&](glm::vec2 q) { const glm::vec2 rel = q - glm::vec2(din.pos.x, din.pos.z); const float a = glm::dot(rel, glm::vec2(din.fwd.x, din.fwd.z)), b = glm::dot(rel, glm::vec2(din.right.x, din.right.z)); return a > 1.5f && a < 7.5f + speed && std::abs(b) < 2.1f; };
                for (int j = 0; j < g.n; ++j) if (j != i && in_way(xz(glm::vec3(JS(g.car[size_t(j)]).st.body[3])))) blocked = true;
                if (on_foot && in_way(xz(pp))) blocked = true;
                if (blocked) { o = race::DriverOut{}; o.brake = 1.0f; c.wait_t += dt; }
                const bool open = [&] { for (int j = 0; j < g.n; ++j) if (j != i && glm::distance(xz(glm::vec3(JS(g.car[size_t(j)]).st.body[3])), xz(g.slots[size_t(c.slot)].p)) < 4.6f) return false; return !(on_foot && glm::distance(xz(pp), xz(g.slots[size_t(c.slot)].p)) < 3.0f); }();
                if (ahead < 0.45f) { o = race::DriverOut{}; o.brake = 1.0f; o.hand = 1.0f; }
                if (open && ((ahead < 0.45f && speed < 0.4f) || c.wait_t > 8.0f || ahead < -3.0f)) {
                    // ON ITS SLOT: set straight by the crew (a step of under a metre when it drove in; `wait_t`: lifted in)
                    const float miss = glm::distance(xz(din.pos), xz(g.slots[size_t(c.slot)].p));
                    const glm::vec3 sp = g.slots[size_t(c.slot)].p;
                    const float yaw = g.slots[size_t(c.slot)].yaw;
                    say("%s's car on slot %d (set straight over %.1f m%s)", who_name(i), c.slot + 1, double(miss), c.wait_t > 8.0f ? ", lifted in: its way was shut" : "");
                    const int who = c.who;
                    leave_wheel(c);
                    if (phys) { eng.physics_->vehicle_teleport(glm::vec3(sp.x, eng.sys<CarGroundSys>().car_ground(sp.x, sp.z) + 0.3f, sp.z), -yaw); eng.physics_->vehicle_input(0.0f, 0.0f, 1.0f, 1.0f, dt, 0.0f); }
                    else eng.sys<CarGroundSys>().car_settle(J, glm::vec3(sp.x, 0.0f, sp.z), -yaw);
                    if (who >= kRacers) { g.people[size_t(who)].task = i; }      // (the mechanic who brought it looks it over)
                    c.job = Job::Check; c.job_t = 0.0f;
                    continue;
                }
            }
            if (c.drv.wants_reset || (c.sim && eng.sys<CarCrashSys>().car_engine_health(J) < 0.08f)) {
                if (eng.sys<CarCrashSys>().car_engine_health(J) < 0.5f) { eng.sys<CarCrashSys>().car_damage_reset(J); c.sim.reset(); }
                put_on_track(c, race::put_back_s(c.drv, T), 0.0f, "stuck on its way back");
                c.drv.put_back(1.0f); if (c.job == Job::Dock) { c.job = Job::Home; c.slot = -1; }
                continue;
            }
        }
        if (race_on && !slowing && (c.drv.wants_reset || disabled)) {
            const bool dead = disabled || (g.paved && wrecked(c));
            if (dead) {
                eng.sys<CarCrashSys>().car_damage_reset(J);
                c.sim.reset();
            }
            put_on_track(c, race::put_back_s(c.drv, T), 0.0f, dead ? "its engine was dead: mended" : c.drv.flip_t > 3.0f ? "on its roof" : "off the track or stuck");
            c.drv.put_back(dead ? c.drv.repair_hold() : 2.0f);
            continue;
        }
        c.out = o;
        if (phys) continue;            // (minigame_drive hands it to the physics next frame)
        // ITS OWN PHYSICS
        if (g.paved) {
            const auto body=glm::vec3(J.st.body[3]);
            northbank::rails().nearby(body,10.f,prop_break::session(),[&](const PhysOrientedBox& box) {
                race::Solid wall;
                wall.fixed=true;
                wall.material=box.material;
                wall.body=glm::rotate(glm::mat4(1.f),box.yaw,glm::vec3(0,1,0));
                wall.body[3]=glm::vec4(box.center,1.f);
                wall.lo=-box.half_extents;
                wall.hi=box.half_extents;
                walls.push_back(wall);
            });
            for (const auto& wall:g.barriers) {
                const glm::vec3 delta=body-glm::clamp(body,wall.lo,wall.hi);
                if (glm::dot(delta,delta)<100.f) walls.push_back(wall);
            }
        }
        {
            const auto* damage=eng.cdmg_ ? eng.cdmg_->car(J,false) : nullptr;
            float grip[4],drag[4];
            PhysicsWorld::WheelFit fit[4]{};
            for (int w=0;w<4;++w) {
                const auto p=glm::vec3(J.st.wheel[w][3]);
                race_track::Near n;
                const bool on=g.paved && race_track::nearest(T,p.x,p.z,32.f,n) &&
                    (std::abs(n.d)<=hw+.15f || std::abs(race::timing_offset(T,n.s,n.d))<=race_track::pit_half_width()+.6f);
                const float gravel=g.paved && !on ? northbank::gravel_at(p.x,p.z):0.f;
                const float verge=std::lerp(.61f,northbank::gravel_grip,gravel);
                grip[w]=(g.paved ? (on ? 1.f:verge):kDirtGrip)*eng.sys<CarCrashSys>().car_wheel_grip(J,w);
                drag[w]=g.paved ? (on ? 0.f:std::lerp(.055f,northbank::gravel_drag,gravel)):kDirtDrag;
                if (damage) {
                    const auto& st=damage->st;
                    fit[w]={st.align[w].toe,st.axle_camber(w,J.tune.wheel_pos[w].x),bool(st.flat&(1u<<w)),
                            damage->running_gear.transmission(w),st.hub_bend[w],st.arm_peak[w]};
                    if (!w) fit[w].impressions=st.impressions;
                    fit[w].gearbox=damage->running_gear.gearbox;
                    fit[w].history=st.history[w];
                    fit[w].spoiler_loss=st.aero_damage(w>=2);
                    fit[w].arch_rub=st.arch_contact(w,J.tune.wheel_pos[w],J.wheel_radius);
                }
                fit[w].loose=!g.paved ? .52f:on ? 0.f:std::max(.35f,gravel);
                if (on && eng.env_) fit[w].water=std::clamp(std::max(eng.env_->wet,eng.env_->rain*1.5f),0.f,1.f);
                const bool lost=damage && (damage->st.lost & (1u<<(car_damage::kWheelBit+w)));
                if (lost!=c.sim->wheel_is_off(w)) c.sim->wheel_off(w,lost);
            }
            c.sim->set_surface(grip,drag,fit);
            // The wheel fits already transmit the gearbox and axle losses.
            if (damage) o.throttle*=damage->running_gear.motor_power();
        }
        if (g.paved) {
            TrackSetup setup=c.strategy.tune; setup.active=true;
            setup.limit=din.caution_limit;
            c.sim->track_setup(setup,c.slipstream,&c.strategy.live);
            o.throttle*=eng.sys<CarCrashSys>().car_engine_health(J);
        }
        c.obstacles=std::move(walls);
        c.sim->input(o.throttle, o.steer, o.brake, o.hand, std::max(o.throttle, 0.0f));
        if (c.shared) c.acc=eng.physics_accumulator_;
        else {
            c.acc = std::min(c.acc + dt, 8.0f * kStep);
            race::CarWorld W; W.G = &g.G; W.solids = c.obstacles.data(); W.n_solids = c.obstacles.size(); W.dt = kStep;
            while (c.acc >= kStep) {
                c.acc -= kStep;
                c.motion.capture(*c.sim);
                c.sim->step(kStep, W);
            }
        }
        if (!c.sim->finite()) { say("%s's car: its physics blew up - set back", who_name(i)); c.sim.reset(); put_on_track(c, c.s, 0.0f, "physics"); continue; }
        auto& K = *c.sim;
        K.read_motion(J.st);
        // A race driver can leave this car, or hand it to the player.
        // Record its own solver's running gear before the handover.
        if (eng.cdmg_) {
            std::vector<glm::vec3> nodes;
            std::vector<float> rest,loads,beams;
            const bool folded=K.take_bent(nodes,rest);
            std::vector<glm::vec3> points;
            const bool stressed=K.take_overload(loads,points,&beams);
            if (folded || stressed) if (auto* d=eng.cdmg_->car(J,true)) {
                auto& cage=d->st.cage;
                if (folded && cage.pos.size()==nodes.size() && cage.beams.size()==rest.size()) {
                    cage.pos=std::move(nodes);
                    for (size_t k=0;k<rest.size();++k) cage.beams[k].rest=rest[k];
                    car_damage::shell_damage(d->st,J.tune.wheel_pos,J.wheel_radius);
                    ++d->st.gen;
                }
                if (stressed) car_damage::overload(d->st,d->model->pieces,points,loads,car_damage::kHpPerMetre,&beams);
                d->placed_dirty=true;
                ++d->changes;
            }
            WheelHistory history[4];
            car_lattice::Record panels{};
            const bool worn=K.read_history(history,panels);
            glm::vec3 bends[4];
            float arms[4];
            bool bent=false;
            for (int w=0;w<4;++w) {
                bends[w]=K.corner(w).bend;
                arms[w]=K.arm_damage(w);
                bent |= bends[w]!=glm::vec3(0) || arms[w]>0;
            }
            if (worn || bent) if (auto* damage=eng.cdmg_->car(J,true)) {
                if (damage->st.panels(panels)) ++damage->changes;
                const bool wheels=damage->st.remember(history);
                if (car_damage::hub_damage(damage->st,bends,J.tune.wheel_pos,arms) || wheels)
                    damage->placed_dirty=true;
            }
        }
        // (blows dent it as they dent the player's)
        // A spinning car can hit the same rail with its nose, then its tail.
        // Suppress repeated samples at one end while allowing the other hit.
        c.hit_cool = std::max(0.0f, c.hit_cool - dt);
        const cage_car::Hit* worst = nullptr;
        auto local=[&](glm::vec3 point) {return glm::transpose(glm::mat3(J.st.body))*(point-glm::vec3(J.st.body[3]));};
        for (const auto& h:c.sim->hits()) {
            if (!h.fresh || h.closing<=3.5f || (worst && h.closing<=worst->closing)) continue;
            if (!h.other && (!g.paved || h.closing<=6.f || (h.normal.y>.8f && J.st.body[1].y>.5f))) continue;
            if (c.hit_cool>0.f && (!g.paved || glm::distance(local(h.point),c.hit_local)<1.6f)) continue;
            worst=&h;
        }
        // Opponents have their own cage simulation. Its hit normal also
        // points out of the car, so the same post damage applies here.
        if (g.paved && worst && !worst->other && eng.rbreak_) {
            const float work=.5f*J.tune.mass*worst->closing*worst->closing;
            std::vector<uint32_t> updates;
            if (roadside::bend_rail(worst->point,-worst->normal,work,eng.rbreak_->remake,updates))
                for (auto* car:eng.jeep_all_) if (car) car->obst_sig=~size_t(0);
        }
        if (eng.cdmg_ && worst) {
            eng.cdmg_->hit(J,worst->point,worst->normal,worst->closing,worst->slide,"a race car");
            c.hit_local=local(worst->point);
            c.hit_cool=.5f;
        }
        // Car::step accumulates up to 64 hits across all physics steps.
        // Drain it once per rendered frame so later crashes still register.
        c.sim->hits().clear();

        // Interpolate only once the physics and damage work is finished.
        // Match the player's fraction on the shared clock, or the remaining
        // time in this car's local accumulator while it drives independently.
        J.posed = true; J.brake_in = o.brake;
        c.motion.present(J.st, c.acc / kStep, c.jumped);
        const auto& prev = c.jumped ? J.st : c.previous;
        J.body_prev = prev.body;
        eng.sys<CarSeatsSys>().jeep_place(J, prev, dt);
        // The player car goes through jeep_tick. Opponents have separate
        // physics, so feed their actual wheel contacts to the same effects.
        J.throttle_in=o.throttle;
        if (!c.jumped && glm::distance(eng.player_.position,glm::vec3(J.st.body[3]))<220.f)
            eng.sys<CarLampsSys>().jeep_marks(J,dt);
        if (log_on() && g.M.phase == mg::Phase::Running && g.race_t < 8.0f && eng.frame_number_ % 30 == 0)
            say("  %s's car drawn moving %.2f m this frame at %.1f m/s (its step: %.2f m)", who_name(i), double(glm::distance(glm::vec3(J.st.body[3]), glm::vec3(J.body_prev[3]))), double(glm::length(J.st.velocity)), double(glm::length(J.st.velocity) * dt));
        c.jumped = false;
    }
    });

    // ---- THE CREW: fetch what has no driver, look every car over on its slot
    const bool resetting = g.M.phase == mg::Phase::Resetting;
    auto free_crew = [&]() { int best = -1; for (int k = 0; k < kCrew; ++k) { const Person& P = g.people[size_t(kRacers + k)]; if (P.task < 0 && P.car < 0) { best = kRacers + k; break; } } return best; };
    vibe::fn_part([&] {
    for (int i = 0; !g.paved && i < g.n && (resetting || racing); ++i) {
        RaceCar& c = g.car[size_t(i)];
        JeepState& J = JS(c);
        const glm::vec3 cp(J.st.body[3]);
        if (&J == eng.jeep_ && J.driving) { if (c.job == Job::Fix || c.job == Job::Fetch) { for (Person& P : g.people) if (P.task == i) P.task = -1; c.job = Job::Fetch; } continue; }      // (the player sits in it: they wait)
        int who = -1;
        for (int k = kRacers; k < kPeople; ++k) if (g.people[size_t(k)].task == i) who = k;
        if ((c.job == Job::Home || c.job == Job::Dock) && c.who < 0) { c.job = Job::Fetch; c.slot = -1; c.job_t = 0.0f; }      // (its driver was put out of it)
        if (c.job == Job::Fetch && resetting) {
            if (who < 0) {
                who = free_crew();
                if (who < 0 || g.truck.phase != 0) continue;
                g.people[size_t(who)].task = i;
                const float dist = glm::distance(xz(g.people[size_t(who)].pos), xz(cp));
                say("a mechanic goes for %s's car, %.0f m away%s%s", who_name(i), double(dist), dist > 90.0f ? " - in the pickup" : " - on foot", wrecked(c) ? " (a wreck)" : "");
                if (dist > 90.0f && c.on_line && std::abs(c.d) < 250.0f) {
                    // the pickup: out of the pit lane, round the track to it, and on round to the pit
                    Pickup& K = g.truck;
                    K.path.clear(); K.seg = 0; K.crew = who; K.car = i; K.phase = 1; K.wait = 0.0f;
                    K.path.push_back(xz(K.pos));
                    race_track::Near n0;
                    if (const int ih = lane_index(T, xz(K.pos)); ih >= 0) {
                        // (down the pit lane to its exit, onto the track there - 2026-12-07)
                        for (size_t q = size_t(ih) + 1; q < T.pit_line.size(); ++q) K.path.push_back(glm::vec2(T.pit_line[q].x, T.pit_line[q].z));
                        n0.s = race_track::pit_exit_s(T) - 6.0f;
                    } else {
                        if (const RaceGame::Spot* s = spot("lane_out")) K.path.push_back(s->p);
                        race_track::nearest(T, K.path.back().x, K.path.back().y, 80.0f, n0);
                    }
                    const float span = race::wrap(c.s - 10.0f - (n0.s + 12.0f), T.length);
                    for (float a = 0.0f; a <= span; a += 6.0f) { const glm::vec3 q = race_track::at(T, n0.s + 12.0f + a, nullptr); K.path.push_back(xz(q)); }
                    g.people[size_t(who)].shown = false;
                }
                continue;
            }
            Person& P = g.people[size_t(who)];
            const glm::vec2 by = xz(glm::vec3(J.st.body * glm::vec4(J.exit_left, 1.0f)));
            if (g.truck.phase == 1 && g.truck.crew == who) continue;        // (on his way in the pickup)
            if (!c.on_line || std::abs(c.d) > 250.0f) {
                // (too far off for anybody to walk: brought back on the truck, out of sight - set down behind the grid)
                c.job_t += dt;
                if (c.job_t > 12.0f) { eng.sys<CarCrashSys>().car_damage_reset(J); put_on_track(c, race::wrap(g.slot_s[3] - 45.0f, T.length), 0.0f, "brought back from a long way off"); P.pos = glm::vec3(J.st.body[3]); c.job = Job::Fix; c.job_t = 99.0f; }
                continue;
            }
            if (go(P, by, 3.2f, dt)) { c.job = Job::Fix; c.job_t = 0.0f; }
            place_p(P);
        } else if (c.job == Job::Fix && who >= 0) {
            Person& P = g.people[size_t(who)];
            const bool bad = wrecked(c);
            if (c.job_t < 1.0f && bad && c.job_t + dt >= 1.0f) say("%s's car is a wreck: mended where it lies", who_name(i));
            c.job_t += dt;
            P.pose = npc::Pose::Work; P.yaw = turn_to(P.yaw, yaw_of(xz(cp) - xz(P.pos)), 5.0f * dt); P.shown = true; place_p(P);
            if (c.job_t > (bad ? 5.0f : 1.2f)) {
                if (bad) { eng.sys<CarCrashSys>().car_damage_reset(J); put_on_track(c, c.on_line ? c.s : g.slot_s[3] - 45.0f, c.on_line ? c.d : 0.0f, "righted and mended by the crew"); --c.prog.resets; }
                take_wheel(c, who); P.task = -1; c.drv = race::Driver{}; c.slot = -1; c.job = Job::Home;
                say("a mechanic takes %s's car back to the grid", who_name(i));
            }
        } else if (c.job == Job::Check) {
            if (who < 0) { who = free_crew(); if (who < 0) continue; g.people[size_t(who)].task = i; }
            Person& P = g.people[size_t(who)];
            float hx, z0, z1; J.body_box(hx, z0, z1);
            const glm::vec2 at = xz(glm::vec3(J.st.body * glm::vec4(-hx - 0.55f, 0.0f, z0 * 0.55f, 1.0f)));
            if (!go(P, at, 3.0f, dt)) { place_p(P); continue; }
            const float need = eng.sys<CarCrashSys>().car_engine_health(J) < 0.97f ? 6.0f : 2.5f;
            if (c.job_t == 0.0f) say("a mechanic looks over %s's car on slot %d (%.0f s)", who_name(i), c.slot + 1, double(need));
            c.job_t += dt;
            P.pose = npc::Pose::Work; P.yaw = turn_to(P.yaw, yaw_of(xz(cp) - xz(P.pos)), 5.0f * dt); place_p(P);
            if (c.job_t > need) { eng.sys<CarCrashSys>().car_damage_reset(J); c.job = Job::Done; P.task = -1; P.pose = npc::Pose::Stand; }
        }
    }
    });
    if (log_on() && resetting && eng.frame_number_ % 300 == 0)
        for (int i = 0; i < g.n; ++i) { const RaceCar& c = g.car[size_t(i)]; if (c.job != Job::Done) say("  %s's car: %s, who %d, at %.0f m of the lap, %.1f m off the line, %.1f m/s, throttle %.1f brake %.1f%s", who_name(i), job_name(c.job), c.who, double(g.C.rel(c.s)), double(c.d), double(glm::length(JS(c).st.velocity)), double(c.out.throttle), double(c.out.brake), c.J == eng.jeep_ ? " (physics)" : ""); }
    // (the mechanics with nothing to do: back to the pit)
    for (int k = kRacers; !g.paved && k < kPeople; ++k) {
        Person& P = g.people[size_t(k)];
        if (P.car >= 0 || P.task >= 0 || !P.shown) continue;
        if (go(P, P.home, 1.6f, dt)) P.yaw = turn_to(P.yaw, P.home_yaw, 4.0f * dt);
        place_p(P);
    }
    // THE PICKUP
    vibe::fn_part([&] {
    {
        Pickup& K = g.truck;
        if (K.phase != 0 && K.seg + 1 < K.path.size()) {
            const glm::vec2 to = K.path[K.seg + 1] - xz(K.pos);
            const float L = glm::length(to);
            bool blocked = on_foot && glm::distance(xz(pp), xz(K.pos)) < 7.0f && glm::dot(xz(pp) - xz(K.pos), dir_of(K.yaw)) > 0.0f;
            for (const RaceCar& c : g.car) { const glm::vec2 rel = xz(glm::vec3(JS(c).st.body[3])) - xz(K.pos); const float a = glm::dot(rel, dir_of(K.yaw)); if (a > 0.0f && a < 9.0f && glm::length(rel - dir_of(K.yaw) * a) < 2.6f && int(&c - g.car.data()) != K.car) blocked = true; }
            K.speed = blocked ? 0.0f : std::min(K.speed + 5.0f * dt, 14.0f);
            if (L < 0.5f) ++K.seg;
            else { K.pos.x += to.x / L * std::min(L, K.speed * dt); K.pos.z += to.y / L * std::min(L, K.speed * dt); K.yaw = turn_to(K.yaw, yaw_of(to / L), 1.8f * dt); }
        } else if (K.phase == 1) {
            // there: the mechanic gets out beside it, the pickup goes on round to the pit
            Person& P = g.people[size_t(K.crew)];
            const glm::vec2 r(-dir_of(K.yaw).y, dir_of(K.yaw).x);
            P.pos = K.pos + glm::vec3(-r.x * 1.6f, 0.0f, -r.y * 1.6f); P.shown = true; place_p(P);
            race_track::Near n0; race_track::nearest(T, K.pos.x, K.pos.z, 80.0f, n0);
            race_track::Near n1; glm::vec2 in = K.home;
            const int ih = lane_index(T, K.home);
            if (ih >= 0) n1.s = race_track::pit_entry_s(T) + 4.0f;      // (round to the pit lane's entry, down the lane to the pit - 2026-12-07)
            else {
                if (const RaceGame::Spot* s = spot("lane_in")) in = s->p;
                race_track::nearest(T, in.x, in.y, 80.0f, n1);
            }
            K.path.clear(); K.seg = 0; K.path.push_back(xz(K.pos));
            const float span = race::wrap(n1.s - (n0.s + 16.0f), T.length);
            const float side = g.car[size_t(K.car)].d > 0.0f ? -2.6f : 2.6f;      // (round the car it came for)
            for (float a = 0.0f; a <= span; a += 6.0f) { glm::vec2 ad; const glm::vec3 q = race_track::at(T, n0.s + 16.0f + a, &ad); K.path.push_back(xz(q) + glm::vec2(-ad.y, ad.x) * (a < 30.0f ? side : 0.0f)); }
            if (ih >= 0) for (int q = 2; q <= ih; ++q) K.path.push_back(glm::vec2(T.pit_line[size_t(q)].x, T.pit_line[size_t(q)].z));
            else K.path.push_back(in);
            K.path.push_back(K.home);
            K.phase = 2; K.speed = 0.0f;
        } else if (K.phase == 2) { K.phase = 0; K.speed = 0.0f; K.yaw = K.home_yaw; }
        const float y = eng.sys<CarGroundSys>().car_ground(K.pos.x, K.pos.z);
        K.pos.y = in_pit(xz(K.pos)) ? std::max(y, g.pit_y + g.pit_slab) : y;
    }
    });

    // ---- a test's run (VIBE_TEST_RACE)
    vibe::fn_part([&] {
    if (const char* tm = test_mode()) {
        g.test_t += dt;
        const std::string mode = north_test() ? "results" : tm;
        auto shot = [&](int k, const char* name) { if (!g.test_shot[k] && eng.opts_.screenshot_burst <= 1) { g.test_shot[k] = true; eng.pending_screenshot_path_ = std::string("build/trshot/race_shot_") + name + ".png"; say("picture %s", eng.pending_screenshot_path_.c_str()); } };
        vibe::fn_part([&] {
        if (g.test_stage == 0 && g.test_t > 6.0f && g.g_ok && g.cars_found) {
            eng.player_.position = glm::vec3(g.circle.x, eng.sys<CarGroundSys>().people_ground(g.circle.x, g.circle.y) + 1.0f, g.circle.y); eng.player_.velocity = glm::vec3(0.0f);
            g.test_stage = 1; g.test_t = 0.0f;
        } else if (g.test_stage == 1 && g.test_t > 3.0f && mode != "armed" && g.M.phase == mg::Phase::Armed) {
            // (to the car's door, and in two seconds later: the ground under a car is made ready as somebody comes up to it)
            auto* target=&JS(g.car[2]);
            g.telemetry=std::string_view(tm)=="northbank-data" || std::string_view(tm)=="northbank-pit";
            if (g.paved && (std::string_view(tm)=="northbank-apex" || std::string_view(tm)=="northbank-comet" ||
                            std::string_view(tm)=="northbank-data" || std::string_view(tm)=="northbank-kerb" ||
                            std::string_view(tm)=="northbank-gravel")) {
                const int bay=std::string_view(tm)=="northbank-comet" ? northbank::coupe_bay:northbank::formula_bay;
                for (auto* candidate:eng.jeep_all_) if (candidate->cup_bay==bay) target=candidate;
            }
            const JeepState& J = *target;
            const glm::vec3 door = glm::vec3(J.st.body * glm::vec4(J.exit_left * glm::vec3(1.25f, 1.0f, 1.0f), 1.0f));
            eng.player_.position = glm::vec3(door.x, eng.sys<CarGroundSys>().people_ground(door.x, door.z) + 1.0f, door.z); eng.player_.velocity = glm::vec3(0.0f);
            g.test_stage = 10; g.test_t = 0.0f;
        } else if (g.test_stage == 10 && g.test_t > 2.0f) {
            g.test_use = true;
            g.test_stage = 2; g.test_t = 0.0f;
        } else if (g.test_stage == 2) {
            // Give the cars an approach velocity on the start straight.
            // The race handles the collision, damage and any caution.
            const bool pileup=std::string_view(tm)=="northbank-pileup";
            const bool contact=pileup || std::string_view(tm)=="northbank-contact" || mode=="contact";
            if (contact && g.M.phase==mg::Phase::Running && g.race_t>=4.f && !g.test_shot[7]) {
                const auto& player=JS(g.car[g.player_car]);
                const auto forward=-glm::vec3(player.st.body[2]);
                int placed=0;
                for (auto& rival:g.car) if (rival.sim && rival.shared) {
                    const float ahead=pileup ? (placed==0 ? 11.6f:5.7f):-6.5f;
                    const float across=pileup ? (placed==0 ? -.2f:.1f):.6f;
                    glm::vec3 p=glm::vec3(player.st.body[3])+ahead*forward+across*glm::vec3(player.st.body[0]);
                    p.y=g.G.at(p.x,p.z)+.1f;
                    rival.sim->teleport(glm::rotate(glm::translate(glm::mat4(1),p),
                        -yaw_of(xz(forward)),glm::vec3(0,1,0)));
                    rival.sim->start_motion(pileup ? (placed==0 ? 1.f*forward:player.st.velocity)
                                                   : player.st.velocity+14.f*forward,0);
                    rival.jumped=true;
                    if (++placed==(pileup ? 2:1)) break;
                }
                if (placed>0) {
                    g.test_shot[7]=true;
                    say("staged race contact at %.1f m/s",glm::length(player.st.velocity));
                }
            }
            if (contact && g.test_shot[7] && !g.test_shot[8] && g.race_t>=4.45f) {
                shot(8,pileup ? "northbank_pileup":g.paved ? "northbank_contact":"dirt_contact");
                for (int i=0;i<g.n;++i) {
                    auto& J=JS(g.car[i]);
                    const auto* d=eng.cdmg_ ? eng.cdmg_->car(J,false):nullptr;
                    say("contact check %s speed %.2f m/s crush %.1f mm lost mask 0x%04x",
                        who_name(i),glm::length(J.st.velocity),
                        d ? 1000.f*car_damage::max_displacement(d->st.cage):0.f,
                        d ? unsigned(d->st.lost):0u);
                }
            }
            if (std::string_view(tm)=="northbank-pit" && g.M.phase==mg::Phase::Running && g.race_t>=4) {
                place_cup_car(g.car[g.player_car],g.garage[2],1.57079633f);
                g.hold_t=8;
                g.test_stage=6;
                say("pit test arrived");
            }
            if (g.M.phase == mg::Phase::Countdown && g.M.count_left < 2.4f) shot(0, "count");
            if (g.M.phase == mg::Phase::Running && g.race_t > 1.6f) shot(4, "start");      // (the cars just off the grid: where they were drawn smeared - 2026-12-08)
            if (g.M.phase == mg::Phase::Running && g.race_t > 30.0f) shot(1, "mid");
            if (mode == "wreck" && g.M.phase == mg::Phase::Running && g.race_t > 25.0f) {
                RaceCar& c = g.car[size_t(g.player_car)];
                glm::vec2 dir; glm::vec3 p = race_track::at(T, c.s, &dir);
                p.x += -dir.y * (hw + 4.0f); p.z += dir.x * (hw + 4.0f); p.y = eng.sys<CarGroundSys>().car_ground(p.x, p.z) + 1.6f;
                eng.physics_->vehicle_teleport(p, -yaw_of(dir) + 0.6f, 3.0f);
                g.test_use = true;
                say("the test: the player's car thrown on its roof beside the track, the player out");
                g.test_stage = 3; g.test_t = 0.0f;
            }
            if (mode == "leave" && g.M.phase == mg::Phase::Running && g.race_t > 4.0f) {
                // (2026-12-08) the player's car set down well outside the race's area, and left standing there
                RaceCar& c = g.car[size_t(g.player_car)];
                glm::vec2 dir; glm::vec3 p = race_track::at(T, c.s, &dir);
                const float out_m = hw + g.def.leave + 40.0f;
                p.x += dir.y * out_m; p.z -= dir.x * out_m; p.y = eng.sys<CarGroundSys>().car_ground(p.x, p.z) + 0.4f;
                eng.physics_->vehicle_teleport(p, -yaw_of(dir));
                say("the test: the player's car set down %.0f m beside the track, outside the race's area (%.0f m from it)", double(out_m), double(from_race_area(T, xz(p))));
                g.test_stage = 5; g.test_t = 0.0f;
            }
            if (g.M.phase == mg::Phase::Finished && g.M.t > 2.0f) shot(2, "results");
            if (g.M.phase == mg::Phase::Finished && g.M.t > 5.0f && eng.jeep_->driving && mode != "results") { g.test_use = true; g.test_stage = 3; g.test_t = 0.0f; }
        } else if (g.test_stage==6 && g.service.done) {
            say("pit test released at %.2f seconds",g.service.stopped);
            g.test_stage=7;
        } else if (g.test_stage == 5) {
            if (g.warn > 0.0f && g.warn < 6.0f) shot(5, "leave_warn");
            if (g.fail_t > 0.0f && g.fail_t < 6.0f) shot(6, "leave_failed");
            if (g.M.phase == mg::Phase::Resetting && g.test_t > 25.0f && eng.jeep_->driving) { g.test_use = true; g.test_stage = 3; g.test_t = 0.0f; }      // (out: the crew fetches it)
        } else if (g.test_stage == 3) {
            bool work = false; for (const Person& P : g.people) work = work || (P.pose == npc::Pose::Work && P.shown);
            if (g.M.phase == mg::Phase::Resetting && work) shot(3, "crew");
            if (g.M.phase == mg::Phase::Idle) { say("the test: reset done %.0f s after the player got out", double(g.test_t)); g.test_stage = 4; }
        }
        });
    }
    });
}

// ---------------------------------------------------------------------------------------------------------------
// THE PEOPLE AND THE PICKUP, drawn by the NPC world's renderer
void RaceGameCity::minigame_views(std::vector<npc::View>& views) {
    if (!g.usable || !g.pit || !globe::current().home) return;
    if (glm::distance(xz(eng.player_.position), g.circle) > 1200.0f) return;
    auto JS = [](const RaceCar& c) -> JeepState& { return *static_cast<JeepState*>(c.J); };
    npc::View none;
    none.kind = npc::Kind::Person; none.hidden = true; none.car = npc::kNoCar; none.pos = kAway;
    const size_t first = std::max(views.size(), size_t(npc::kMaxViews));
    while (views.size() < first) { none.id = uint16_t(views.size()); views.push_back(none); }
    static const uint8_t looks[kPeople] = { 2, 5, 8, 1, 4, 7, 10 };
    for (int k = 0; k < kPeople; ++k) {
        const Person& P = g.people[size_t(k)];
        npc::View v;
        v.id = uint16_t(views.size()); v.kind = npc::Kind::Person; v.car = npc::kNoCar;
        v.look = uint8_t((uint8_t(npc::Dress::Worker) << 4) | looks[k]);
        v.hidden = !P.shown; v.pose = P.pose; v.pos = P.shown ? P.pos : kAway; v.yaw = P.yaw; v.speed = P.speed;
        if (k >= kRacers && P.pose == npc::Pose::Stand) v.style = uint8_t(k % 3);
        if (P.car >= 0 && g.cars_found) {
            // (at the wheel: on the driver's seat)
            const JeepState& J = JS(g.car[size_t(P.car)]);
            const glm::vec3 f = -glm::vec3(J.st.body[2]);
            v.hidden = false; v.pose = npc::Pose::Sit; v.speed = 0.0f;
            const auto slot=std::find(eng.jeep_all_.begin(),eng.jeep_all_.end(),&J);
            if (slot!=eng.jeep_all_.end() && slot-eng.jeep_all_.begin()<256) {
                v.seat=uint8_t(slot-eng.jeep_all_.begin());
                v.style=race_seat::style;
            }
            v.pos = glm::vec3(J.st.body * glm::vec4(J.hip + glm::vec3(0.0f, -0.08f, 0.0f), 1.0f)); v.yaw = yaw_of(glm::vec2(f.x, f.z));
        }
        views.push_back(v);
    }
    if (g.paved) {
        if (g.M.phase==mg::Phase::Running && g.player_car>=0 && g.service.stopped>0 && !g.service.done) {
            const auto& J=JS(g.car[g.player_car]);
            const float t=g.service.stopped;
            for (int k=0;k<4;++k) {
                npc::View v;
                v.id=uint16_t(views.size()); v.kind=npc::Kind::Person; v.car=npc::kNoCar;
                v.look=uint8_t((uint8_t(npc::Dress::Worker)<<4)|looks[k+3]);
                const auto wheel=glm::vec3(J.st.wheel[k][3]);
                const auto side=glm::vec3(J.st.body[0])*(J.tune.wheel_pos[k].x<0 ? -1.f:1.f);
                const float walk=std::clamp(std::max(1-t,t+1-g.service.duration),0.f,1.f);
                v.pos=wheel+side*(.57f+walk*1.65f);
                v.pos.y=eng.sys<CarGroundSys>().people_ground(v.pos.x,v.pos.z);
                v.pose=walk>0 ? npc::Pose::Walk:npc::Pose::Work;
                v.speed=walk>0 ? 1.65f:0;
                v.yaw=yaw_of(xz(t<5 ? -side:side));
                v.hidden=false;
                views.push_back(v);
            }
        }
        return;
    }
    npc::View car;
    car.id = uint16_t(views.size()); car.kind = npc::Kind::Car;
    car.pose = g.truck.phase == 0 ? npc::Pose::Park : npc::Pose::Drive;
    car.look = npc::car_look(npc::kPickup, uint8_t(npc::kCarKinds * 2));
    car.pos = g.truck.pos; car.yaw = g.truck.yaw; car.speed = g.truck.speed; car.car = npc::kNoCar;
    views.push_back(car);
}

// ---------------------------------------------------------------------------------------------------------------
// THE HUD
void RaceGameCity::minigame_hud() {
    if ((!g.usable && !review.playing) || !eng.imgui_initialized_ || eng.state_ != State::Playing || !eng.jeep_) return;
    static const bool no_hud = std::getenv("VIBE_SHOT_NO_HUD") != nullptr;
    if (no_hud) return;
    const float away = glm::distance(xz(eng.player_.position), g.circle);
    if (!review.playing && away > 900.0f && g.M.phase==mg::Phase::Idle && player_cash() == mg::kPocketMoney && g.warn < 0.0f && g.fail_t <= 0.0f) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float s = hud::scale(disp.y);
    ImFont* f0 = eng.font_hud_ ? eng.font_hud_ : ImGui::GetFont();
    ImFont* f1 = eng.font_hud_big_ ? eng.font_hud_big_ : f0;
    // (the look: ui/hud_style.h - white and grey on translucent panels; red / green / the mission's yellow only where they mean something)
    const ImU32 white = hud::kText, dim = hud::kSoft, mute = hud::kMute, green = hud::kGood, red = hud::kBad;
    auto size_of = [&](ImFont* f, float px, const char* t) { return f->CalcTextSizeA(px, 1e6f, 0.0f, t); };
    auto text = [&](ImFont* f, float px, ImVec2 p, ImU32 col, const char* t) { hud::text(dl, f, px, p, col, t); };
    auto centred = [&](ImFont* f, float px, float cx, float y, ImU32 col, const char* t) { return hud::text_c(dl, f, px, cx, y, col, t); };
    const mg::Phase ph = g.M.phase;
    const bool solo = !eng.net_ || eng.net_->role()==net::Role::Solo;
    char b[160];
    if (review.playing) {
        const auto& frames=review.frames();
        const float start=frames.front().time,end=frames.back().time;
        const bool marker=review.marker()>=start && review.marker()<=end;
        const float x=disp.x*.5f,u=std::min(s,disp.x/1000.f);
        const auto along=[&](float t){return x+u*790.f*((t-start)/(end-start)-.5f);};
        hud::panel(dl,{x-422*u,22*u},{x+422*u,145*u},u,1,IM_COL32(12,14,18,202));
        std::snprintf(b,sizeof(b),"%s    %.2fx  [F4]       %s  [F8]       RETURN  [F5]",
                      review.head.paused ? "PAUSED":"REPLAY",double(review.rate()),
                      review.camera==0 ? "CHASE" : review.camera==1 ? "TRACKSIDE" : "ORBIT");
        centred(f1,26*u,x,33*u,white,b);
        std::snprintf(b,sizeof(b),"%.0f km/h     %+.3f s  %s",double(review.kmh),
                      double(review.head.time-(marker ? review.marker():start)),marker ? "FROM IMPACT":"FROM START");
        centred(f0,21*u,x,65*u,white,b);
        dl->AddLine({along(start),97*u},{along(end),97*u},mute,3*u);
        const float playhead=along(review.head.time);
        dl->AddLine({along(start),97*u},{playhead,97*u},green,3*u);
        if (marker) {
            const float event=along(review.marker());
            dl->AddLine({event,89*u},{event,105*u},IM_COL32(255,176,77,255),4*u);
        }
        dl->AddCircleFilled({playhead,97*u},5*u,white);
        const auto& snapshot=frames[review.head.index(frames)].structure;
        const char* page=review.head.paused && snapshot.available ?
            (review.wheels ? "     CHASSIS  [END]":"     WHEELS  [END]"):"";
        std::snprintf(b,sizeof(b),"%s  [SPACE]     STEP  [LEFT / RIGHT]     %s  [HOME]%s",
                      review.head.paused ? "PLAY":"PAUSE",marker ? "IMPACT":"START",page);
        centred(f0,20*u,x,111*u,dim,b);
        if (review.head.paused)
            review_instruments(dl,disp,f0,f1,s,review,eng.jeep_->tune.cage_nodes);
        return;
    }
    // (THE CASH is the HUD's own since 2026-12-07: ui_gamehud.cpp, top right, the amount alone)
    // THE LABEL over the circle, close up only (mg::label_alpha: whole within 40 m, gone at 55 m; 2026-12-07 - it was
    // seen from 600 m). From afar the map (M) and the minimap show where the game is (ui/ui_map.cpp).
    const float label_a = mg::label_alpha(away);
    if (label_a > 0.004f && (ph == mg::Phase::Idle || ph == mg::Phase::Armed || ph == mg::Phase::Resetting) && !eng.jeep_->driving) {
        const glm::vec3 at(g.circle.x, eng.sys<CarGroundSys>().people_ground(g.circle.x, g.circle.y) + 3.4f, g.circle.y);
        const glm::vec4 cl = eng.current_frame_view_.vp * glm::vec4(at, 1.0f);
        const bool inside=g.paved && away<g.def.radius && ph==mg::Phase::Idle;
        if (g.paved && ph==mg::Phase::Idle && !inside) {
            glm::vec4 prev{};
            for (int i=0;i<=64;++i) {
                const float a=6.2831853f*float(i)/64.f;
                const auto p=g.circle+g.def.radius*glm::vec2(std::cos(a),std::sin(a));
                const auto v=eng.current_frame_view_.vp*glm::vec4(p.x,g.pit_y+.1f,p.y,1.f);
                auto screen=[&](glm::vec4 q) { return ImVec2((q.x/q.w+1.f)*disp.x*.5f,(q.y/q.w+1.f)*disp.y*.5f); };
                if (i && prev.w>.3f && v.w>.3f)
                    dl->AddLine(screen(prev),screen(v),hud::fade(hud::kMission,label_a*.78f),2.5f*s);
                prev=v;
            }
        }
        if (inside || cl.w > 0.3f) {
            const ImVec2 sp=inside ? ImVec2(disp.x*.5f,disp.y*.72f) :
                ImVec2((cl.x / cl.w * 0.5f + 0.5f) * disp.x, (cl.y / cl.w * 0.5f + 0.5f) * disp.y);
            if (sp.x > 0.0f && sp.y > 0.0f && sp.x < disp.x && sp.y < disp.y) {
                const float k = s;
                const std::string action = g.start_requested ? "Preparing the grid..." : "Press " + eng.sys<HudSys>().bind_label(Action::Use) + " to enter race";
                const char* sub = !solo ? "Single player only" : ph == mg::Phase::Resetting ? "Crew is resetting the cars" : ph == mg::Phase::Armed ? "Get in a car" : g.M.must_leave ? "Step out and in again to race" : away < g.def.radius ? action.c_str() : "Step into the circle";
                std::snprintf(b, sizeof(b), away > 30.0f ? "%s  %.0f m" : "%s", g.def.name.c_str(), double(away));
                const ImVec2 t1 = size_of(f0, 24.0f * k, b), t2 = size_of(f0, 18.0f * k, sub);
                const float w = std::max(t1.x, t2.x) + 48.0f * k, h = t1.y + t2.y + 18.0f * k;
                hud::panel(dl, ImVec2(sp.x - 0.5f * w, sp.y - h), ImVec2(sp.x + 0.5f * w, sp.y), k, label_a);
                // (a small marker of the mission's colour on the panel's left: the same yellow as its icon on the map)
                dl->AddCircleFilled(ImVec2(sp.x - 0.5f * w + 13.0f * k, sp.y - h + 7.0f * k + 0.5f * t1.y), 4.0f * k, hud::fade(ph == mg::Phase::Resetting ? red : hud::kMission, label_a), 12);
                dl->AddLine(ImVec2(sp.x, sp.y), ImVec2(sp.x, sp.y + 10.0f * k), hud::fade(hud::kLine, label_a * 3.0f), 1.0f * k);
                hud::text_c(dl, f0, 24.0f * k, sp.x + 9.0f * k, sp.y - h + 7.0f * k, white, b, label_a);
                hud::text_c(dl, f0, 18.0f * k, sp.x + 9.0f * k, sp.y - h + 9.0f * k + t1.y, ph == mg::Phase::Resetting ? white : dim, sub, label_a);
            }
        }
    }
    const float cx = 0.5f * disp.x;
    // THE PROMPT in the circle
    if (ph == mg::Phase::Armed && solo) {
        std::snprintf(b, sizeof(b), "%s - %d laps - prize %s", g.def.note.empty() ? "Get in a car to race" : g.def.note.c_str(), g.def.laps, mg::cash_text(g.def.prize[0]).c_str());
        const ImVec2 t1 = size_of(f1, 34.0f * s, g.def.name.c_str()), t2 = size_of(f0, 22.0f * s, b);
        const float w = std::max(t1.x, t2.x) + 56.0f * s, y = disp.y * 0.68f;
        hud::panel(dl, ImVec2(cx - 0.5f * w, y), ImVec2(cx + 0.5f * w, y + t1.y + t2.y + 32.0f * s), s);
        centred(f1, 34.0f * s, cx, y + 12.0f * s, white, g.def.name.c_str());
        centred(f0, 22.0f * s, cx, y + 18.0f * s + t1.y, dim, b);
        if (g.paved) {
            const auto format=g.weekend.format;
            const float left=38*s, top=152*s;
            hud::panel(dl,{left,top},{left+405*s,top+285*s},s);
            if (format==race::Format::Championship)
                std::snprintf(b,sizeof(b),"F1    CHAMPIONSHIP    %d / 3",g.weekend.round%3+1);
            else std::snprintf(b,sizeof(b),"F1    %s",format==race::Format::Sprint ? "QUICK RACE":"QUALIFYING + RACE");
            text(f1,26*s,{left+16*s,top+14*s},white,b);
            const auto& q=g.tune;
            const char* rows[]={"Springs","Front brake bias","Differential","Cold pressure","Wing",
                "ABS","Traction control","Diff preload","Engine braking","Fuel load","Tyre"};
            const char* units[]={"%","%"," x"," psi","%"," / 6"," / 6"," Nm","%"," L",""};
            const float value[]={q.spring*100,q.bias*100,q.differential,q.psi,q.wing*100,
                q.abs_level,q.tc,q.preload,q.coast*100,q.tank,q.compound};
            const int page=g.row<5 ? 0:5;
            for (int k=page;k<(page ? TrackSetup::rows:5);++k) {
                const float y0=top+(56+(k-page)*30)*s;
                auto colour=k==g.row ? hud::kMission:dim;
                text(f0,22*s,{left+16*s,y0},colour,rows[k]);
                std::snprintf(b,sizeof(b),k==2 ? "%.1f%s":"%.0f%s",value[k],units[k]);
                text(f0,22*s,{left+285*s,y0},colour,k==10 ?
                    (q.compound==0 ? "MEDIUM":q.compound==1 ? "SOFT":"WET"):b);
            }
            text(f0,19*s,{left+16*s,top+246*s},dim,page ?
                "2 / 2     F2   Select     F3 / F4   Adjust":"1 / 2     F2   Select     F3 / F4   Adjust");
        }
    }
    if (ph == mg::Phase::Resetting && away < 80.0f && !eng.jeep_->driving) {
        int done = 0; for (const RaceCar& c : g.car) done += c.job == Job::Done ? 1 : 0;
        std::snprintf(b, sizeof(b), "Crew is resetting the cars  %d / %d", done, int(g.car.size()));
        hud::message(dl, f0, s, cx, disp.y * 0.80f, b, white);
    }
    // THE LIGHTS: five, one more red each second; all green at GO
    if (ph == mg::Phase::Countdown || (ph == mg::Phase::Running && g.go_t < 1.6f)) {
        const bool go = ph == mg::Phase::Running;
        const int n = std::max(1, int(std::ceil(g.cfg.countdown)));
        const float r = 20.0f * s, gap = 14.0f * s, w = float(n) * 2.0f * r + float(n - 1) * gap, y = disp.y * 0.16f;
        hud::panel(dl, ImVec2(cx - 0.5f * w - 18.0f * s, y - r - 14.0f * s), ImVec2(cx + 0.5f * w + 18.0f * s, y + r + 14.0f * s), s, 1.0f, IM_COL32(10, 12, 16, 200));
        for (int i = 0; i < n; ++i) {
            const ImVec2 c(cx - 0.5f * w + r + float(i) * (2.0f * r + gap), y);
            const bool lit = go || i < g.lights;
            dl->AddCircleFilled(c, r, lit ? (go ? green : red) : IM_COL32(255, 255, 255, 22), 32);
            if (!lit) dl->AddCircle(c, r, hud::kLine, 32, 1.0f * s);
        }
        if (go) centred(f1, 96.0f * s, cx, y + r + 26.0f * s, green, "GO");
        else { std::snprintf(b, sizeof(b), "%d", int(std::ceil(g.M.count_left))); centred(f1, 96.0f * s, cx, y + r + 26.0f * s, white, b); }
    }
    // THE RACE: lap and times on the left, the places under them, the player's place large
    if (ph == mg::Phase::Running && g.player_car >= 0) {
        const race::Progress& P = g.car[size_t(g.player_car)].prog;
        const float x = 34.0f * s, y = 190.0f * s, w = 310.0f * s;
        hud::panel(dl, ImVec2(x, y), ImVec2(x + w, y + (g.paved ? 348.f:286.f)*s), s);
        if (g.weekend.qualifying) std::snprintf(b,sizeof(b),"QUALIFY");
        else std::snprintf(b, sizeof(b), "LAP %d / %d", std::min(P.lap + 1, g.def.laps), g.def.laps);
        text(f1, 34.0f * s, ImVec2(x + 16.0f * s, y + 12.0f * s), white, b);
        const int place = race::place_of(g.order, g.player_car);
        const ImVec2 ps = size_of(f1, 48.0f * s, race::place_name(place));
        text(f1, 48.0f * s, ImVec2(x + w - ps.x - 16.0f * s, y + 6.0f * s), white, race::place_name(place));
        std::snprintf(b, sizeof(b), "TIME  %s", race::time_text(std::max(P.total_t, 0.001f)).c_str()); text(f0, 22.0f * s, ImVec2(x + 16.0f * s, y + 64.0f * s), white, b);
        std::snprintf(b, sizeof(b), "LAP   %s", race::time_text(std::max(P.lap_t, 0.001f)).c_str()); text(f0, 22.0f * s, ImVec2(x + 16.0f * s, y + 91.0f * s), dim, b);
        std::snprintf(b, sizeof(b), "BEST  %s", race::time_text(P.best_lap).c_str()); text(f0, 22.0f * s, ImVec2(x + 16.0f * s, y + 118.0f * s), dim, b);
        dl->AddLine(ImVec2(x + 16.0f * s, y + 148.0f * s), ImVec2(x + w - 16.0f * s, y + 148.0f * s), hud::kLine, 1.0f * s);
        const float lead = g.car[size_t(g.order[0])].prog.score(g.C);
        for (int k = 0; k < g.n; ++k) {
            const int i = g.order[size_t(k)];
            const bool me = i == g.player_car;
            const float ry = y + 158.0f * s + float(k) * 31.0f * s;
            if (me) dl->AddRectFilled(ImVec2(x + 8.0f * s, ry - 2.0f * s), ImVec2(x + w - 8.0f * s, ry + 27.0f * s), IM_COL32(255, 255, 255, 30), 4.0f * s);
            const glm::vec3 col = race::driver_tune(g.car[size_t(i)].tune).colour;
            dl->AddRectFilled(ImVec2(x + 14.0f * s, ry + 5.0f * s), ImVec2(x + 18.0f * s, ry + 22.0f * s), me ? white : IM_COL32(int(col.x * 255), int(col.y * 255), int(col.z * 255), 255), 1.0f * s);
            std::snprintf(b, sizeof(b), "%d  %s", k + 1, who_name(i)); text(f0, 22.0f * s, ImVec2(x + 28.0f * s, ry), me ? white : dim, b);
            const race::Progress& Q = g.car[size_t(i)].prog;
            if (Q.finished) std::snprintf(b, sizeof(b), "%s", race::time_text(Q.finish_t).c_str());
            else if (k == 0) std::snprintf(b, sizeof(b), "LAP %d", std::min(Q.lap + 1, g.def.laps));
            else std::snprintf(b, sizeof(b), "+%.0f m", double(std::max(0.0f, lead - Q.score(g.C))));
            const ImVec2 ts = size_of(f0, 22.0f * s, b);
            text(f0, 22.0f * s, ImVec2(x + w - ts.x - 16.0f * s, ry), me ? white : mute, b);
        }
        if (g.paved && eng.physics_) {
            const float top=y+356.f*s;
            hud::panel(dl,ImVec2(x,top),ImVec2(x+w,top+208.f*s),s);
            const int sec=P.split;
            const auto time=race::time_text(sec<0 ? 0.f:P.sector[sec]);
            if (sec<0) std::snprintf(b,sizeof(b),"SECTOR  1 / 3");
            else if (!P.has_delta) std::snprintf(b,sizeof(b),"S%d    %s",sec+1,time.c_str());
            else std::snprintf(b,sizeof(b),"S%d    %s   %+.2f",sec+1,time.c_str(),P.split_delta);
            text(f0,21.f*s,ImVec2(x+16.f*s,top+9.f*s),
                 !P.has_delta ? white : P.split_delta<=0.f ? IM_COL32(112,234,159,255) : hud::kMission,b);
            const float disc=eng.physics_->vehicle_hottest_disc();
            const float engine=eng.sys<CarCrashSys>().car_engine_health(*eng.jeep_);
            const auto* damage=eng.cdmg_ ? eng.cdmg_->car(*eng.jeep_,false):nullptr;
            const auto warning=damage ? damage->running_gear.alert():car_engine::RunningGear::Alert{};
            const char* tyre=nullptr;
            constexpr const char* corners[]={"FL","FR","RL","RR"};
            for (int i=0;i<4;++i) if (eng.sys<CarCrashSys>().car_tyre_flat(*eng.jeep_,i)) { tyre=corners[i]; break; }
            if (g.service.done) std::snprintf(b,sizeof(b),"PIT   READY");
            else if (g.service.stopped>0.f) std::snprintf(b,sizeof(b),"PIT   %s   %.1f s",
                g.service.label(),g.service.duration-g.service.stopped);
            else if (engine<car_engine::kDead) std::snprintf(b,sizeof(b),"ENGINE OUT");
            else if (warning.urgent) std::snprintf(b,sizeof(b),"%s   PIT",warning.label);
            else if (tyre) std::snprintf(b,sizeof(b),"TYRE  %s   PIT FOR REPAIR",tyre);
            else if (warning.label) std::snprintf(b,sizeof(b),"%s   PIT",warning.label);
            else std::snprintf(b,sizeof(b),"BRAKE %.0f C    ENG %.0f%%",disc,engine*100.f);
            const auto tint=tyre || engine<.5f || disc>475.f || warning.urgent ? red : warning.label ? hud::kMission:dim;
            text(f0,19.f*s,ImVec2(x+16.f*s,top+39.f*s),tint,b);
            for (int w0=0;w0<4;++w0) {
                auto q=g.stint.tyre[w0];
                const auto fault=damage ? car_damage::wheel_fault(damage->st,w0):car_damage::WheelFault{};
                const bool repair=fault.severity>=.2f;
                if (damage && (damage->st.lost & (1u<<(car_damage::kWheelBit+w0))))
                    std::snprintf(b,sizeof(b),"%s    WHEEL OFF",corners[w0]);
                else if (repair)
                    std::snprintf(b,sizeof(b),"%s   %.0f C   %.1f psi   %s -%.0f%%",corners[w0],
                                  q.celsius,q.psi,fault.part,100*fault.severity);
                else
                    std::snprintf(b,sizeof(b),"%s    %.0f C    %.1f psi    %.0f%%   %s",corners[w0],
                                  q.celsius,q.psi,100*(1-q.wear),q.flat_mm>.7f ? "FLAT":"");
                text(f0,18*s,{x+16*s,top+(69+24*w0)*s},fault.severity>=.7f ? red:
                    repair || q.flat_mm>.7f || q.wear>.8f ? hud::kMission:dim,b);
            }
            const auto& setup=g.car[g.player_car].strategy.tune;
            std::snprintf(b,sizeof(b),"%.1f L   F10 DATA   F11 %s",setup.fuel,g.service.label());
            text(f0,18*s,{x+16*s,top+173*s},setup.fuel<3 ? red:white,b);
            if (g.telemetry) {
                const auto& live=g.stint;
                const auto& trace=g.trace;
                const float tx=disp.x-460*s,topData=171*s;
                const float ty=topData+125*s;
                hud::panel(dl,{tx,topData},{tx+426*s,ty+431*s},s);
                // In wheel coordinates, acceleration is up and braking
                // is down. The rim is the grip available on this surface.
                text(f0,18*s,{tx+16*s,topData+11*s},hud::kMission,"GRIP USED");
                text(f0,16*s,{tx+162*s,topData+12*s},dim,"UP  DRIVE     DOWN  BRAKE");
                for (int w=0;w<4;++w) {
                    const auto& t=live.tyre[w];
                    const float use=std::hypot(t.along,t.across);
                    const bool loaded=t.load>1.f;
                    const ImVec2 c(tx+(63+100*w)*s,topData+66*s);
                    const float r=29*s;
                    const auto colour=!loaded ? mute:t.sliding>.55f ? red:use>.86f ? hud::kMission:green;
                    dl->AddCircleFilled(c,r,IM_COL32(0,0,0,85),32);
                    dl->AddLine({c.x-r,c.y},{c.x+r,c.y},IM_COL32(255,255,255,65));
                    dl->AddLine({c.x,c.y-r},{c.x,c.y+r},IM_COL32(255,255,255,65));
                    dl->AddCircle(c,r,loaded ? dim:mute,32,1.5f*s);
                    if (loaded) {
                        const float k=r/std::max(1.f,use);
                        const ImVec2 tip(c.x+t.across*k,c.y-t.along*k);
                        dl->AddLine(c,tip,colour,3*s);
                        dl->AddCircleFilled(tip,4.7f*s,colour,12);
                        std::snprintf(b,sizeof(b),"%s %.0f%%",corners[w],100*std::min(use,1.f));
                    } else std::snprintf(b,sizeof(b),"%s  --",corners[w]);
                    text(f0,17*s,{c.x-32*s,topData+100*s},colour,b);
                }
                dl->AddLine({tx+16*s,ty},{tx+410*s,ty},IM_COL32(255,255,255,62));
                auto line=[&](float y1,ImU32 colour,const char* str) {
                    text(f0,18*s,{tx+16*s,ty+y1*s},colour,str);
                };
                line(13,hud::kMission,"TYRES     IN  /  MID  /  OUT       CORE       LOAD");
                for (int w0=0;w0<4;++w0) {
                    const auto& t=live.tyre[w0];
                    std::snprintf(b,sizeof(b),"%s      %3.0f   /   %3.0f   /   %3.0f       %.0f C       %.1f kN",
                        corners[w0],t.inner,t.middle,t.outer,t.carcass,t.load*.001f);
                    line(41+24*w0,white,b);
                }
                std::snprintf(b,sizeof(b),"AERO   %.0f / %.0f N      WAKE   %.0f%%",live.front_n,live.rear_n,100*live.draft);
                line(145,white,b);
                std::snprintf(b,sizeof(b),"DAMAGE   F %.0f%%    R %.0f%%    FLOOR %.0f%%",100*live.nose,100*live.tail,100*live.floor);
                line(170,std::max({live.nose,live.tail,live.floor})>.2f ? red:dim,b);
                std::snprintf(b,sizeof(b),"RACK  %+.1f Nm    TC %.0f%%    ABS %.0f%%",live.torque,100*live.cut,100*live.brake_release);
                line(195,white,b);
                std::snprintf(b,sizeof(b),"RUBBER %.0f%%    DEBRIS %.0f%%    DRYING %.0f%%",100*setup.rubber,100*setup.marbles,100*setup.dry);
                line(220,dim,b);
                if (trace.comparable) std::snprintf(b,sizeof(b),"CURRENT  /  BEST       DELTA  %+.3f s",trace.delta);
                else std::snprintf(b,sizeof(b),"CURRENT LAP      %.1f L / min",live.fuel_flow*60);
                line(256,hud::kMission,b);
                // Plot the last fifth of a lap against the same distance
                // on the reference. Brake and throttle share the lower strip.
                for (int n=1;n<=100;++n) {
                    const int j=trace.last-100+n;
                    if (j<=0) continue;
                    auto plot=[&](float a,float b1,float baseline,float scale,ImU32 col) {
                        const float px=tx+(16+3.9f*n)*s;
                        dl->AddLine({px-3.9f*s,ty+(baseline-a*scale)*s},
                            {px,ty+(baseline-b1*scale)*s},col,1.8f*s);
                    };
                    const auto& a=trace.now[j-1]; const auto& v=trace.now[j];
                    if (trace.comparable) plot(trace.best[j-1].speed,trace.best[j].speed,355,.19f,dim);
                    plot(a.speed,v.speed,355,.19f,white);
                    plot(a.gas,v.gas,391,29,green); plot(a.brake,v.brake,391,29,red);
                }
                line(399,white,"SPEED");
                text(f0,18*s,{tx+114*s,ty+399*s},green,"THROTTLE");
                text(f0,18*s,{tx+254*s,ty+399*s},red,"BRAKE");
            }
            if (g.flags.safety>0 || g.flags.yellow>0 || g.weekend.wait>0) {
                if (g.weekend.wait>0) std::snprintf(b,sizeof(b),"Waiting for the field    %.0f s",30-g.weekend.wait);
                else if (g.flags.safety>0) std::snprintf(b,sizeof(b),"SAFETY CAR    76 km/h     %.0f s",g.flags.safety);
                else std::snprintf(b,sizeof(b),"YELLOW FLAG    SECTOR %d",1+int(3*g.C.rel(g.flags.sector)/g.C.length));
                centred(f1,32*s,cx,disp.y*.12f,hud::kMission,b);
            }
        }
        const char* warn = P.wrong_way ? "WRONG WAY" : P.missed ? "MISSED CHECKPOINT - GO BACK" : g.out_t > 1.0f ? "GET BACK IN THE CAR" : nullptr;
        if (warn && std::fmod(g.race_t, 0.8f) < 0.55f) centred(f1, 46.0f * s, cx, disp.y * 0.26f, red, warn);
    }
    // LEFT THE RACE'S AREA (2026-12-08): the warning with its count, then the FAILED board
    if (g.warn >= 0.0f && (ph == mg::Phase::Countdown || ph == mg::Phase::Running)) {
        std::snprintf(b, sizeof(b), "RETURN TO THE RACE - %d s", int(std::ceil(g.warn)));
        char sub[96]; std::snprintf(sub, sizeof(sub), "You are %.0f m from the track", double(g.from_area));
        const ImVec2 t1 = size_of(f1, 44.0f * s, b), t2 = size_of(f0, 22.0f * s, sub);
        const float w = std::max(t1.x, t2.x) + 64.0f * s, y = disp.y * 0.34f;
        hud::panel(dl, ImVec2(cx - 0.5f * w, y), ImVec2(cx + 0.5f * w, y + t1.y + t2.y + 34.0f * s), s, 1.0f, IM_COL32(10, 12, 16, 205));
        centred(f1, 44.0f * s, cx, y + 12.0f * s, std::fmod(g.warn, 1.0f) > 0.35f ? red : white, b);
        centred(f0, 22.0f * s, cx, y + 20.0f * s + t1.y, dim, sub);
    }
    if (g.fail_t > 0.0f) {
        const float a = std::min(1.0f, g.fail_t / 0.6f);
        const char* sub = "You left the race - the crew takes the cars back to the grid";
        const ImVec2 t1 = size_of(f1, 72.0f * s, "RACE FAILED"), t2 = size_of(f0, 22.0f * s, sub);
        const float w = std::max(t1.x, t2.x) + 72.0f * s, y = disp.y * 0.26f;
        hud::panel(dl, ImVec2(cx - 0.5f * w, y), ImVec2(cx + 0.5f * w, y + t1.y + t2.y + 40.0f * s), s, a, IM_COL32(10, 12, 16, 215));
        hud::text_c(dl, f1, 72.0f * s, cx, y + 14.0f * s, red, "RACE FAILED", a);
        hud::text_c(dl, f0, 22.0f * s, cx, y + 24.0f * s + t1.y, dim, sub, a);
    }
    if (g.toast_t > 0.0f && !(ph == mg::Phase::Running && g.go_t < 1.6f)) centred(f1, 56.0f * s, cx, disp.y * 0.20f, white, g.toast.c_str());
    // THE RESULTS
    if (ph == mg::Phase::Finished && g.have_result) {
        const bool series=g.paved && g.weekend.format==race::Format::Championship;
        const float extra=g.paved ? 88.f*s : 0;
        const float w = 620.0f * s, h = (series ? 438.f:392.f)*s+extra, x = cx - 0.5f * w, y = disp.y * 0.18f;
        hud::panel(dl, ImVec2(x, y), ImVec2(x + w, y + h), s, 1.0f, IM_COL32(10, 12, 16, 205));
        const float tw = hud::spaced_w(f0, 22.0f * s, "RESULTS");
        hud::spaced(dl, f0, 22.0f * s, ImVec2(cx - 0.5f * tw, y + 22.0f * s), white, "RESULTS");
        text(f0, 18.0f * s, ImVec2(x + 300.0f * s, y + 72.0f * s), mute, "TIME"); text(f0, 18.0f * s, ImVec2(x + 420.0f * s, y + 72.0f * s), mute, "BEST LAP"); text(f0, 18.0f * s, ImVec2(x + 540.0f * s, y + 72.0f * s), mute, "PRIZE");
        for (int k = 0; k < g.n; ++k) {
            const int i = g.result[size_t(k)];
            const bool me = i == g.player_car;
            const float ry = y + 102.0f * s + float(k) * 44.0f * s;
            if (me) dl->AddRectFilled(ImVec2(x + 12.0f * s, ry - 4.0f * s), ImVec2(x + w - 12.0f * s, ry + 36.0f * s), IM_COL32(255, 255, 255, 30), 4.0f * s);
            const ImU32 col = me ? white : dim;
            text(f1, 30.0f * s, ImVec2(x + 28.0f * s, ry), k == 0 ? hud::kMission : col, race::place_name(k));
            text(f1, 30.0f * s, ImVec2(x + 120.0f * s, ry), col, who_name(i));
            if (series) {
                std::snprintf(b,sizeof(b),"%d pts",g.weekend.points[g.car[i].tune]);
                text(f0,19*s,{x+225*s,ry+6*s},hud::kMission,b);
            }
            text(f0, 24.0f * s, ImVec2(x + 300.0f * s, ry + 4.0f * s), col, g.res_fin[size_t(i)] ? race::time_text(g.res_time[size_t(i)]).c_str() : "STILL OUT");
            text(f0, 24.0f * s, ImVec2(x + 420.0f * s, ry + 4.0f * s), col, race::time_text(g.res_best[size_t(i)]).c_str());
            const long long prize = mg::prize_for(g.def, k, g.res_fin[size_t(i)]);
            text(f0, 24.0f * s, ImVec2(x + 540.0f * s, ry + 4.0f * s), prize > 0 ? green : col, mg::cash_text(prize).c_str());
        }
        if (g.M.paid > 0) std::snprintf(b, sizeof(b), "YOU FINISHED %s - YOU WIN %s", race::place_name(g.M.place), mg::cash_text(g.M.paid).c_str());
        else if (g.M.place >= 0) std::snprintf(b, sizeof(b), "YOU FINISHED %s", race::place_name(g.M.place));
        else std::snprintf(b, sizeof(b), "DID NOT FINISH");
        centred(f1, 32.0f * s, cx, y + 292.0f * s+extra, g.M.paid > 0 ? green : white, b);
        if (series) {
            auto standings=g.weekend.standings();
            int first=standings[0];
            std::snprintf(b,sizeof(b),"ROUND %d / 3    %s  %s     YOU  %s",g.weekend.round,
                g.weekend.round==3 ? "CHAMPION":"LEADER",first==5 ? "YOU":race::driver_tune(first).name,
                race::place_name(race::place_of(standings,5)));
            centred(f0,23*s,cx,y+338*s+extra,hud::kMission,b);
        }
        centred(f0,20*s,cx,y+h-48*s,mute,g.paved ? "Exit the car to return the field to the garages" : "Get out of the car - the crew takes it back to the grid");
    }
}

}  // namespace vibe
