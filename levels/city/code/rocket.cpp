// The launch site and its rocket.
//
// The site (assets/rocket/site.mesh, house.mesh - built by tools/rocket/make_rocket.py in
// Blender) stands on a terrace on the coast east of home (terrain.h kLaunchSite*): a concrete
// apron, the launch mount, the tower with its arms, a tank farm, light masts, and up the
// slope a control house with the launch button. They are static level meshes like the chapel.
//
// The rocket (rocket.mesh) is drawn with a model matrix. Pressing E at the button starts a
// ten second count; the flight itself is RocketSim (engine/rocket_sim.h): real orbital
// mechanics in double precision - up to a 180 km orbit, once round the planet, a retrograde
// burn, entry and a powered landing back on the mount. The rocket's place in the world is
// the simulation's, on the round planet: downrange it sinks below the horizon, and a
// revolution later it comes back from the other side.
//
// Far away the rocket is drawn as a proxy: on the line of sight, at a distance the depth
// buffer covers, scaled by the same ratio (so it has its true size on screen), and only
// when neither the planet nor the landscape stands in the way.
// Time runs faster while the rocket is out of sight (a real orbit takes an hour and a half).

#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/sector_people.h"
#include "engine/vk_engine/systems/smoke.h"
#include "engine/vk_engine/systems/multiplayer.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/sites.h"
#include "rocket_city.h"
#include "engine/vk_engine/systems/charts.h"
#include "engine/vk_engine/systems/town_bus.h"
#include "engine/vk_engine/place_materials.h"
#include "engine/vk_engine/systems/race_game.h"
#include "engine/vk_engine/systems/power_station.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/systems/beach.h"
#include "engine/vk_engine/systems/airfield.h"
#include "engine/rocket_vent.h"
#include "game/launch_alarm.h"
#include "npc/pad_clearance.h"
#include "engine/rocket_exhaust.h"
#include "engine/car_plate.h"
#include "engine/vk_engine/roadside_props.h"
#include "engine/vk_engine/stop_parts.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/part_blas.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/car_traffic.h"
#include "engine/vk_engine/ui/hud_style.h"
#include "npc/npc.h"
#include "engine/world_places.h"
#include "engine/place_package.h"
#include "engine/resource.h"
#include <glm/gtc/matrix_transform.hpp>
#include <fstream>
#include <string>
#include "engine/audio.h"
#include "engine/world_sound.h"
#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/highway.h"
#include "engine/vk_engine/road_join_fit.h"
#include "engine/vk_engine/road_tone.h"
#include "engine/gpu_particles.h"
#include "engine/globe.h"
#include "engine/net/net.h"
#include "game/level.h"
#include "engine/vk_engine/state/lights.h"     // (light_static_from_mesh: the buildings' lit windows and signs)

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace vibe {

namespace {
constexpr float kMountTop = 20.0f;                       // the mount's table above the terrace (make_rocket.py MZ)
constexpr float kRocketLen = 76.0f;
}  // namespace

namespace {
const char* phase_name(int p) {
    switch (p) {
        case RocketSim::Ascent:  return "ASCENT";
        case RocketSim::Coast:   return "ORBIT";
        case RocketSim::Deorbit: return "DEORBIT BURN";
        case RocketSim::Entry:   return "ENTRY";
        case RocketSim::Landing: return "LANDING BURN";
        case RocketSim::Landed:  return "LANDED";
        case RocketSim::Crashed: return "LOST";
        default:                 return "ON THE PAD";
    }
}
float hash1(float n) { return glm::fract(std::sin(n * 127.1f) * 43758.5453f); }
}  // namespace

// ------------------------------------------------------------------ the site
void RocketCity::place_launch_site() {
    const glm::vec3 pad = places::home().origin("launch_site");      // (levels/city/world/home.places: where the package launch_site stands)
    // THE SITE ITSELF - the pad, its tower, the tank farm, the ground equipment, their colliders - is the place package
    // `launch_site` (levels/city/places/launch_site, streamed: package_stream.cpp; 2026-12-10). What stays here is behaviour:
    // the rocket, the control house and its button, the pad's lights.

    // THE CONTROL HOUSE, THE CAR PARK, ITS ROAD, THE FENCE AND THE GATE are place packages since 2026-12-13
    // (levels/city/places/control_house, launch_car_park, launch_gate: written by vibe_placeauthor, streamed by
    // package_stream.cpp). What stays here is what behaviour asks of them - where the house and the gate stand (the
    // level's `at`), the button in the house and the car park's bays (marks of their sidecars).
    const glm::vec3 hp = places::home().origin("control_house");
    glm::vec3 button(2.55f, 1.39f, 0.0f);      // (house.col `button`: the button's top, house-local - make_rocket.py BUTTON)
    if (const res::Blob b = res::read("pkg:control_house/house.col"); b.ok) {
        const std::string t(b.text());
        if (const size_t at = t.find("\nbutton "); at != std::string::npos) std::sscanf(t.c_str() + at + 1, "button %f %f %f", &button.x, &button.y, &button.z);
    } else log::warnf("[rocket] the package control_house has no house.col - the launch button where the model had it on 2026-12-13");
    eng.launch_gate_ = places::home().origin("launch_gate");      // (its guards' site and its barriers: npc_world.cpp, places/gates.cpp)
    eng.parking_bays_.clear();
    if (const res::Blob b = res::read("pkg:launch_car_park/car_park.col"); b.ok) {
        const glm::vec3 o = places::home().origin("launch_car_park");
        const std::string_view t = b.text();
        for (size_t a = 0; a < t.size();) {
            size_t e = t.find('\n', a);
            if (e == std::string_view::npos) e = t.size();
            const std::string ln(t.substr(a, e - a));
            a = e + 1;
            glm::vec3 p; float yaw = 0.0f, toward = 0.0f;
            if (std::sscanf(ln.c_str(), "bay %f %f %f %f %f", &p.x, &p.y, &p.z, &yaw, &toward) == 5) eng.parking_bays_.push_back(glm::vec4(o + p, yaw));
        }
    } else log::warnf("[rocket] the package launch_car_park has no car_park.col - no bays for the players' cars (vibe_placeauthor launch_car_park)");
    // The site's lights (kind, position, direction: tools/rocket/make_rocket.py writes them).
    eng.pad_lights_.clear();
    // (the file is the package's: the manifest's `lights` line - engine/place_package.h)
    const place_package::Package* site_pk = place_package::open("launch_site");
    const std::string lights_file = site_pk && !site_pk->file_of("lights").empty() ? res::resolve(site_pk->uri(site_pk->file_of("lights"))) : std::string();
    if (lights_file.empty()) log::warnf("[rocket] the package launch_site names no `lights` file - the pad is dark at night (tools/rocket/make_rocket.py)");
    if (std::ifstream lf(lights_file); lf) {
        std::string kind; float x, y, z, dx, dy, dz;
        while (lf >> kind >> x >> y >> z >> dx >> dy >> dz) {
            PadLight L;
            L.kind = kind == "flood" ? 0 : kind == "flash" ? 2 : kind == "work" ? 3 : 1;      // (work: a bulkhead lamp over a vessel's instruments - pad_kit.py)
            L.pos = pad + glm::vec3(x, y, z);
            L.dir = glm::dot(glm::vec3(dx, dy, dz), glm::vec3(dx, dy, dz)) > 1e-6f ? glm::normalize(glm::vec3(dx, dy, dz)) : glm::vec3(0.0f, -1.0f, 0.0f);
            eng.pad_lights_.push_back(L);
        }
    }
    place_office();
    place_gasstation();
    eng.sys<BeachSys>().place_beach();                       // (Shoreside's beach and its bar: levels/city/code/beach.cpp)
    eng.sys<PackagesSys>().place_packages();                    // (the place packages: their models into the level's meshes, their sidecars - places/place_packages.cpp)
    eng.sys<PowerStationSys>().stdet_init();                        // (the station's fine detail and music: its zones, colliders, where the jukebox stands - station_detail.cpp)
    eng.sys<RoadFurnitureSys>().place_bridges();
    eng.sys<AirfieldSys>().airfield_init();                     // (the airfield north of the river: its roofs, pads, colliders - its model is streamed: airfield.cpp)
    eng.sys<PowerStationSys>().quarry_init();                       // (the sandstone quarry west of the castle: what its behaviour needs of the package `quarry` - quarry.cpp)
    eng.sys<PowerStationSys>().power_init();                        // (the nuclear power station on the north coast and the power lines: colliders, lights, the lines' towers as numbers - its model is streamed: power_station.cpp, power_lines.cpp)
    eng.sys<SitesSys>().works_init();                        // (the road works depot by the interchange: the teams' bays and gate from the package `works_depot` - works_depot.cpp)
    eng.sys<RaceGameSys>().place_race_track();                  // (the dirt race track: its walls, boards, gantry, paddock - streamed as the level's meshes - and its ground's finer shape: levels/city/code/race_track.cpp)

    roadside::garden_panels(eng.world_);
    roadside::loose_bins(eng.world_);    // register after the track to keep its existing IDs
    eng.launch_pad_ = pad;
    // The fourth entry carries the heath toggle. Keep the apron green.
    eng.flower_fields_ = {
        {pad.x - 287.f, pad.z - 103.f, 196.f, 95.f},
        {1280.f, -2560.f, 314.f, 147.f},
        {1400.f, -3450.f, 278.f, 138.f}
    };
    eng.launch_house_ = hp;
    eng.launch_button_ = hp + button;
    eng.launch_site_placed_ = true;
    eng.rocket_.sim.reset(RocketSim::kPlanetR + double(pad.y) + double(kMountTop));
    log::infof("[rocket] launch site at (%.0f, %.1f, %.0f), control house at (%.0f, %.1f, %.0f), the gate at (%.0f, %.2f, %.0f), %zu bays in the car park",
               pad.x, pad.y, pad.z, hp.x, hp.y, hp.z, eng.launch_gate_.x, eng.launch_gate_.y, eng.launch_gate_.z, eng.parking_bays_.size());
}

// The launch operations pavilion: the office north of the pad, its glass front to the rocket.
// Modelled in Blender (tools/office/make_office.py -> levels/city/office/): office.mesh, one group
// per material, and office.col - what the player bumps into and where its lights hang.
// (THE LAUNCH SITE'S CAR PARK, ITS ACCESS ROAD, FENCE AND GATE, and THE CASTLE'S CAR PARK were built here box by box at
//  every start - place_parking, place_castle_parking - until 2026-12-13. They are place packages now, written once by
//  tools/place_pkg/author_main.cpp, which is that code: docs/ARCHITECTURE.md "Step P".)
void RocketCity::place_office() {
    // The pavilion's model, colliders, lamps, roof and grass cut are the place package `office` (levels/city/places/office,
    // streamed: package_stream.cpp; 2026-12-10). What its behaviour needs is where it stands.
    eng.office_pos_ = places::home().origin("office");       // (levels/city/world/home.places)
}

// The service station on the coast highway, 300 m north of the launch pad (the model, its
// colliders, lights, roofs and grass-free rectangles all come from tools/gasstation/
// make_gasstation.py; its terrace is in the landscape formula: terrain.h kStation*).
// THE SENIOR OFFICERS' HOUSES (2026-11-29; tools/houses/make_houses.py): four villas on the launch terrace - the place
// package `houses` since 2026-12-10 (levels/city/places/houses; nothing of theirs is code).

void RocketCity::place_gasstation() {
    // THE SERVICE STATION, THE TOWER AND THE HOSPITAL are place packages since 2026-12-10 (levels/city/places/service_station,
    // tower, hospital: models, colliders, lamps, roofs, pads, grass cuts, planting - streamed by package_stream.cpp, read
    // when the eye comes near). What stays here is behaviour that needs a place's position or its own lines:
    eng.station_pos_ = places::home().origin("service_station");      // (levels/city/world/home.places)
    // THE HOSPITAL'S WAYS (2026-12-01; tools/hospital/make_hospital.py): the medics' bay / out / in / stop / apron / door
    // lines of its sidecar (medic_world.cpp, npc/medic.h) - a few hundred bytes, read here so that the ambulances have
    // their ways from the start. VIBE_NO_HOSPITAL=1: no ambulances (and no road to it); VIBE_NO_PLACE=hospital: no model.
    if (!std::getenv("VIBE_NO_HOSPITAL") && place_package::record("hospital")) {
        const glm::vec3 hb = places::home().origin("hospital");      // (levels/city/world/home.places)
        const res::Blob blob = res::read("pkg:hospital/hospital.col");
        int hways = 0;
        if (blob.ok) {
            const std::string_view t = blob.text();
            for (size_t a = 0; a < t.size();) {
                size_t e = t.find('\n', a);
                if (e == std::string_view::npos) e = t.size();
                const std::string ln(t.substr(a, e - a));
                a = e + 1;
                if (eng.sys<InjurySys>().medic_hospital_line(ln.c_str(), hb)) ++hways;
            }
        } else log::warnf("[hospital] %s - no medics' ways", blob.error.c_str());
        log::infof("[hospital] the package hospital at (%.0f, %.1f, %.0f): %d points of the medics' ways", hb.x, hb.y, hb.z, hways);
    }
    log::infof("[station] the service station at (%.0f, %.1f, %.0f) (its model: the package service_station)", eng.station_pos_.x, eng.station_pos_.y, eng.station_pos_.z);
}

void RocketCity::init_rocket_meshes() {
    if (!eng.launch_site_placed_) return;
    auto groups = game::load_mesh_groups("assets/rocket/rocket.mesh");
    size_t tris = 0;
    for (auto& g : groups) {
        dress_group(g.mesh, g.name, glm::vec3(0.0f));
        const game::LevelMesh& lm = g.mesh;
        if (lm.idx.empty()) continue;
        CastleMeshGpu p{};
        p.mesh = create_mesh_from_data(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_,
                                       reinterpret_cast<const Vertex*>(lm.verts.data()),
                                       uint32_t(lm.verts.size()), lm.idx.data(), uint32_t(lm.idx.size()));
        p.tex_albedo = lm.tex_albedo; p.tex_normal = lm.tex_normal;
        p.tint = lm.tint; p.fallback = lm.fallback;
        p.bmin = lm.bmin; p.bmax = lm.bmax;
        tris += lm.idx.size() / 3;
        eng.rocket_parts_.push_back(p);
        eng.rocket_part_glow_.push_back(g.name == "engine_in" ? 1 : 0);
    }
    log::infof("[rocket] vehicle: %zu mesh parts, %zu tris", eng.rocket_parts_.size(), tris);

    // VIBE_ROCKET_SIMTEST=1: fly the whole mission now, in numbers (the log).
    if (std::getenv("VIBE_ROCKET_SIMTEST")) {
        RocketSim s = eng.rocket_.sim;
        s.liftoff();
        int last = -1; double next = 0.0;
        for (long i = 0; i < 4000000 && s.phase != RocketSim::Landed && s.phase != RocketSim::Crashed; ++i) {
            s.step();
            if (int(s.phase) != last || s.t >= next) {
                log::infof("[rocket] sim t=%.0f %s alt %.2f km v %.0f m/s downrange %.1f km prop %.1f%% g %.2f",
                           s.t, phase_name(s.phase), s.alt / 1000.0, s.speed, s.downrange() / 1000.0, s.propellant() * 100.0, s.gload);
                last = int(s.phase); next = s.t + 120.0;
            }
        }
        log::infof("[rocket] sim end: %s at t=%.0f s, %.2f m from the pad", phase_name(s.phase), s.t, s.x);
    }
}

void RocketCity::destroy_rocket() {
    for (auto& g : eng.rocket_parts_) {
        partblas::destroy(eng.device_, eng.allocator_, g.blas_id, g.blas, g.blas_buf, g.blas_alloc);      // (and its compacted copy, if it has one: state/part_blas.h)
        if (g.mesh.vertex_buffer) destroy_mesh(eng.allocator_, g.mesh);
    }
    eng.rocket_parts_.clear();
    eng.rocket_part_glow_.clear();
}

// ------------------------------------------------------------------ the button
bool RocketCity::rocket_button_in_reach() const {
    if (!eng.launch_site_placed_) return false;
    const glm::vec3 eye = eng.player_.eye_position();
    const glm::vec3 to = eng.launch_button_ - eye;
    const float d = glm::length(to);
    if (d > 2.6f) return false;
    const glm::vec3 fwd(std::sin(eng.player_.yaw) * std::cos(eng.player_.pitch), std::sin(eng.player_.pitch), -std::cos(eng.player_.yaw) * std::cos(eng.player_.pitch));
    return d < 0.6f || glm::dot(to / d, fwd) > 0.55f;
}

bool RocketCity::rocket_press_button() {
    if (!rocket_button_in_reach()) return false;
    if (eng.rocket_.stage == 0 && (eng.rocket_.sim.phase == RocketSim::Pad || eng.rocket_.sim.phase == RocketSim::Landed)) {
        eng.rocket_.stage = 1;
        eng.rocket_.countdown = 10.0f;
        eng.rocket_.beep_at = 10;
        eng.rocket_.button_t = static_cast<float>(glfwGetTime());
        if (eng.audio_) eng.world_sound_->play_at(ClipID::Beep, eng.launch_button_, 0.9f, 0.0f, 0.0f);
        log::info("[rocket] launch button pressed: T-10");
        eng.rocket_.net_owner = true; eng.rocket_.net_from = 0;       // (the others are told: rocket_net_send)
        rocket_net_send();
    }
    return true;       // (the key was meant for the button either way)
}

// ------------------------------------------------------------------ the rocket camera
void RocketCity::rocket_toggle_camera() {
    if (!eng.launch_site_placed_) return;
    Rocket& R = eng.rocket_;
    if (!R.cam) {
        if (R.stage != 1 && R.stage != 2) return;        // (something to watch: from the count on)
        R.saved_pos = eng.player_.position; R.saved_yaw = eng.player_.yaw; R.saved_pitch = eng.player_.pitch; R.saved_fly = eng.fly_mode_;
        R.saved_chart = globe::current();
        R.cam = true;
        R.cam_yaw = eng.player_.yaw; R.cam_pitch = eng.player_.pitch;
        R.first = true;
    } else {
        R.cam = false;
        { GlobeChartRef back; back.c = R.saved_chart; eng.sys<ChartsSys>().globe_enter(back); }
        eng.player_.position = R.saved_pos; eng.prev_player_position_ = eng.player_.position; eng.player_.yaw = R.saved_yaw; eng.player_.pitch = R.saved_pitch;
        eng.player_.velocity = glm::vec3(0.0f);
        eng.fly_mode_ = R.saved_fly;
        R.first = true;
    }
}

// ------------------------------------------------------------------ flight
void RocketCity::tick_rocket(float dt) {
    if (!eng.launch_site_placed_) return;
    Rocket& R = eng.rocket_;
    RocketSim& S = R.sim;
    const float now = static_cast<float>(glfwGetTime());

    // VIBE_TEST_ROCKET=<s>: press the button after that many seconds (captures).
    if (static const char* tr = std::getenv("VIBE_TEST_ROCKET"); tr && R.stage == 0 && !R.test_done && now > float(std::atof(tr))) {
        R.test_done = true;
        R.stage = 1; R.countdown = 10.0f; R.beep_at = 10;
        R.net_owner = true; R.net_from = 0;
        rocket_net_send();
        if (const char* skip = std::getenv("VIBE_TEST_ROCKET_T")) R.test_skip = std::atof(skip);
    }

    if (static const char* up = std::getenv("VIBE_TEST_ROCKET_UP"); up && R.stage == 0 && !R.test_done) {      // VIBE_TEST_ROCKET_UP=<s>: the rocket has left that many seconds ago when the game begins (a film's next run of the same launch: tools/video/one_take.py)
        R.test_done = true;
        const double ago = std::atof(up);
        S.liftoff();
        while (S.t < ago - 40.0 && S.phase == RocketSim::Ascent) S.step();
        R.stage = 2; R.acc = 0.0; R.warp = 1.0f; R.thr_vis = 1.0f;
        R.px = S.x; R.py = S.y; R.pux = S.ux; R.puy = S.uy;
        R.trail.clear();
        while (S.t < ago && S.phase == RocketSim::Ascent) {      // (the last seconds as the game does them: their smoke hangs there, as old as it is)
            tick_rocket(1.0f / 60.0f);
            for (auto& p : R.trail) p.t -= 1.0f / 60.0f;
        }
        R.trail_acc = 0.0f;
        for (auto& p : R.trail) p.t -= now - float(eng.frame_clock_s_);      // (the game's first picture takes seconds: by the clock of the next ones)
    }

    // The host simulates pedestrians, including when a guest pressed the button.
    if (eng.npc_ && !eng.sys<SectorPeopleSys>().here()) {
        auto& pad=eng.npc_->launch_pad();
        const bool alarm=launch_alarm::active(R.stage,S.t);
        if (alarm && !pad.active && !eng.npc_->replica()) {
            pad.begin(eng.launch_pad_);
            for (const auto& box:eng.sys<PackagesSys>().pkg_colliders_own()) pad.block(box.min,box.max);
            pad.start();
        } else if (!alarm || eng.npc_->replica()) pad.active=false;
    }

    // Multiplayer: whoever pressed the button tells the others the count and then the flight's time.
    if (R.net_owner && (R.stage == 1 || R.stage == 2)) {
        R.net_sync_t -= dt;
        if (R.net_sync_t <= 0.0f) rocket_net_send();
    } else if (R.stage != 1 && R.stage != 2) { R.net_owner = false; R.net_from = 0; }
    if (R.stage == 1) {                                   // the count
        // A departing launcher must not strand the other players in a hold.
        const bool decide=R.net_owner || (R.clearance_hold && (R.net_sync_t-=dt)<=0.f);
        const bool changed=launch_alarm::advance(R.countdown,R.clearance_hold,dt,decide,[&] {
            return eng.npc_ && (eng.npc_->replica()
                ? std::any_of(eng.npc_views_.begin(),eng.npc_views_.end(),[&](const npc::View& v) {
                    return v.kind==npc::Kind::Person && !v.hidden && launch_alarm::in_plume(v.pos-eng.launch_pad_);
                }) : !eng.npc_->launch_clear());
        });
        if (changed) {
            if (R.net_owner) rocket_net_send();
            log::info(R.clearance_hold ? "[rocket] T-3 holding for pad clearance" : "[rocket] pad clear, resuming count");
        }
        if (R.countdown < float(R.beep_at) - 1.0f && R.beep_at > 1) {
            --R.beep_at;
            if (eng.audio_) eng.world_sound_->play_at(ClipID::Beep, eng.launch_button_, 0.8f, 0.0f, 0.0f);
        }
        // Ignition at T-3: the engines run up against the hold-down clamps.
        R.thr_vis = glm::clamp((launch_alarm::ignition - R.countdown) / 2.4f, 0.0f, 1.0f);
        if (R.countdown <= 0.0f) {
            S.liftoff();
            R.stage = 2; R.acc = 0.0; R.warp = 1.0f;
            R.px = S.x; R.py = S.y; R.pux = S.ux; R.puy = S.uy;
            R.trail.clear();
            log::infof("[rocket] lift-off (frame %d)", int(eng.frame_number_));
            if (std::getenv("VIBE_TEST_ROCKET_CAM") && !R.cam) rocket_toggle_camera();
            if (R.test_skip > 0.0) { while (S.t < R.test_skip && S.phase != RocketSim::Landed && S.phase != RocketSim::Crashed) S.step(); R.px = S.x; R.py = S.y; R.pux = S.ux; R.puy = S.uy; R.test_skip = 0.0; }
        }
    } else if (R.stage == 2) {
        // Time runs faster while there is nothing to see: the climb above the air, the orbit,
        // the long fall back to the air.
        float want = 1.0f;
        switch (S.phase) {
            case RocketSim::Ascent:  want = S.alt > 75.0e3 ? 5.0f : 1.0f; break;
            case RocketSim::Coast:   want = 60.0f; break;
            case RocketSim::Deorbit: want = 6.0f; break;
            case RocketSim::Entry:   want = S.alt > 110.0e3 ? 60.0f : (S.alt > 55.0e3 ? 5.0f : 1.0f); break;
            default: break;
        }
        R.warp += (want - R.warp) * glm::clamp(dt * (want > R.warp ? 0.5f : 2.5f), 0.0f, 1.0f);
        if (std::abs(want - R.warp) < 0.02f) R.warp = want;
        R.acc += double(dt) * double(R.warp);
        int steps = 0;
        while (R.acc >= RocketSim::kDt && steps < 4000) {
            R.px = S.x; R.py = S.y; R.pux = S.ux; R.puy = S.uy;
            const int before = int(S.phase);
            S.step();
            R.acc -= RocketSim::kDt; ++steps;
            if (int(S.phase) != before)
                log::infof("[rocket] T+%.0f s: %s (alt %.1f km, %.0f m/s, %.0f km downrange, propellant %.1f%%)",
                           S.t, phase_name(S.phase), S.alt / 1000.0, S.speed, S.downrange() / 1000.0, S.propellant() * 100.0);
            if (S.phase == RocketSim::Landed || S.phase == RocketSim::Crashed) { R.acc = 0.0; break; }
        }
        // the plume follows the throttle (all 33 engines = 1; the landing burns a few)
        const float thr = float(S.throttle);
        const float tv = thr > 0.0f ? glm::clamp(std::sqrt(thr) * 1.05f, 0.25f, 1.0f) : 0.0f;
        R.thr_vis += (tv - R.thr_vis) * glm::clamp(dt * 6.0f, 0.0f, 1.0f);
        if (S.phase == RocketSim::Landed) { R.stage = 0; R.landed_t = now; R.warp = 1.0f; }
        if (S.phase == RocketSim::Crashed) {
            if (std::abs(S.x) < 20000.0 && globe::current().home) eng.sys<SmokeSys>().spawn_explosion(glm::vec3(R.pos), 6.0f, true);
            R.stage = 3; R.landed_t = now; R.warp = 1.0f;
        }
    } else {
        R.thr_vis += (0.0f - R.thr_vis) * glm::clamp(dt * 3.0f, 0.0f, 1.0f);
        // A lost rocket is replaced on the mount after a while.
        if (R.stage == 3 && now - R.landed_t > 20.0f) { S.reset(S.rs); R.stage = 0; }
    }

    // Where it is now (between the last two steps), on the planet: the simulation's plane is
    // the one through the pad's up and east.
    const double al = R.stage == 2 ? glm::clamp(R.acc / RocketSim::kDt, 0.0, 1.0) : 1.0;
    const double sx = R.stage == 2 ? R.px + (S.x - R.px) * al : S.x, sy = R.stage == 2 ? R.py + (S.y - R.py) * al : S.y;
    glm::dvec2 ax(R.pux + (S.ux - R.pux) * al, R.puy + (S.uy - R.puy) * al);
    if (R.stage != 2) ax = glm::dvec2(0.0, 1.0);
    ax = glm::normalize(ax);
    const globe::Chart home_chart{};
    const glm::dmat3 fp = globe::frame_at(home_chart, double(eng.launch_pad_.x), double(eng.launch_pad_.z));
    R.planet_pos = fp[0] * sx + fp[1] * sy;
    R.planet_axis = fp[0] * ax.x + fp[1] * ax.y;
    R.alt = R.stage == 2 ? float(S.alt) : 0.0f;
    if (R.cam) {
        // Riding along: the camera is put beside the rocket, in whatever chart the engine is in
        // (and that follows - globe_update - as the two go round the planet).
        const glm::dvec3 G = glm::normalize(R.planet_pos);
        const double alt_r = glm::length(R.planet_pos) - globe::kR;
        const glm::dvec2 cp = globe::to_chart(globe::current(), G);
        const glm::dmat3 fr = globe::frame_at(globe::current(), cp.x, cp.y);
        const glm::dvec3 lax(glm::dot(R.planet_axis, fr[0]), glm::dot(R.planet_axis, fr[1]), glm::dot(R.planet_axis, fr[2]));
        // the mouse turns the camera round the rocket
        R.cam_az += eng.player_.yaw - R.cam_yaw;
        R.cam_el = glm::clamp(R.cam_el - (eng.player_.pitch - R.cam_pitch), R.alt < 150.0f ? 0.03f : -1.2f, 1.35f);
        const double dist = 190.0;
        const glm::dvec3 off(std::cos(R.cam_el) * std::sin(R.cam_az) * dist, std::sin(R.cam_el) * dist, -std::cos(R.cam_el) * std::cos(R.cam_az) * dist);
        const glm::dvec3 eye_d = glm::dvec3(cp.x, alt_r, cp.y) + lax * 36.0 + off;
        const glm::vec3 look = glm::normalize(glm::vec3(-off));
        eng.fly_mode_ = true;
        eng.player_.velocity = glm::vec3(0.0f);
        eng.player_.position = glm::vec3(eye_d) - (eng.player_.eye_position() - eng.player_.position);
        eng.prev_player_position_ = eng.player_.position;        // (the view is drawn between the last two physics positions)
        eng.player_.yaw = std::atan2(look.x, -look.z);
        eng.player_.pitch = std::asin(glm::clamp(look.y, -1.0f, 1.0f));
        eng.sys<ChartsSys>().globe_update();
        R.cam_yaw = eng.player_.yaw; R.cam_pitch = eng.player_.pitch;
        if (R.stage != 1 && R.stage != 2 && now - R.landed_t > 12.0f) rocket_toggle_camera();      // the flight is over: back to the player
    }
    // Its place in the engine's coordinates: relative to the eye, in the eye's own east / up /
    // south (the true straight line to it on the round planet - downrange it sinks below the
    // horizon, and it comes back from the other side).
    {
        const globe::Chart& gc = globe::current();
        if (&gc != R.last_chart) { R.first = true; R.last_chart = &gc; }
        const glm::vec3 pe = eng.player_.eye_position();
        const glm::dmat3 fe = globe::frame_at(gc, double(pe.x), double(pe.z));
        const glm::dvec3 rel = R.planet_pos - fe[1] * (globe::kR + double(pe.y));
        R.prev_pos = R.pos; R.prev_axis = R.axis;
        R.pos = glm::dvec3(pe) + glm::dvec3(glm::dot(rel, fe[0]), glm::dot(rel, fe[1]), glm::dot(rel, fe[2]));
        R.axis = glm::normalize(glm::vec3(float(glm::dot(R.planet_axis, fe[0])), float(glm::dot(R.planet_axis, fe[1])), float(glm::dot(R.planet_axis, fe[2]))));
        R.rel = R.pos - glm::dvec3(pe);
    }
    if (R.first) { R.prev_pos = R.pos; R.prev_axis = R.axis; R.first = false; }
    const bool at_home = globe::current().home;

    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    const float dist = float(glm::length(R.pos - glm::dvec3(eye)));
    const bool flying = R.stage == 2 && S.phase != RocketSim::Landed;

    // The cryogenic bleed is independent of ignition and the pad exhaust.
    // Keep its wake fixed to the pad when the rocket leaves it.
    if (at_home && gpup::on() && gpup::smoke_quality() > 0 &&
        (R.stage <= 1 || (flying && S.t < 5.0))) {
        const glm::vec3 base = flying ? eng.launch_pad_ + glm::vec3(0, kMountTop, 0) : glm::vec3(R.pos);
        const glm::vec3 ring = base + glm::vec3(0, rocket_vent::kRing, 0);
        const float range = glm::distance(eye, ring);
        const float rate = rocket_vent::flow_rate(R.stage, R.countdown);
        if (range < 1400.0f) {
            // IN THE FLUID WHEREVER ITS SHAPE CAN BE SEEN (2027-01-02, the owner: "should be part of fluid dynamic physics" - "only if cheap"). Until then from
            // within 150 m, in three grids that stepped whether anybody saw it or not (0.65 ms), and wind-driven puffs beyond, a handful of white
            // dots. Now one grid of its own that rests while it is out of the picture or behind a hill, and steps half as often from 250 m. The
            // puffs are left for beyond 700 m, where it is a smudge of thirty pixels, and for when a car's smoke has the grids.
            static int look = 0; static bool hill = false;
            if (++look % 8 == 1) {      // (over the land between, a little above the plume: it is there before it can be seen)
                hill = false;
                for (int i = 1; i < 24 && range > 150.0f && !hill; ++i) {
                    const glm::vec3 p = glm::mix(eye, ring + glm::vec3(0, 12, 0), float(i) / 24.0f);
                    hill = eng.sample_terrain_height(p.x, p.z) > p.y;
                }
            }
            const float away = glm::smoothstep(580.0f, 700.0f, range);
            const bool volume = range < 700.0f && R.thr_vis<=.05f && rocket_vent::feed(smokevol::inputs(), base, eng.launch_pad_.y, eng.wind_vel_, now, rate * (1.0f - away), flying,
                !hill && rocket_vent::in_view(eng.current_frame_view_.vp, base, eng.wind_vel_), range > 250.0f);
            const float sprite = (volume ? away : 1.0f) * (1.0f - glm::smoothstep(1050.0f, 1400.0f, range));
            if (sprite > 0.0f && rate > 0.0f) {
                static float carry[2]{};
                for (int i = 0; i < 2; ++i) {
                    const auto src = rocket_vent::port(base, i, now, rate);
                    const uint32_t count = gpup::take_rate(carry[i], 18.0f * src.smoke, dt);
                    if (!count) continue;
                    gpup::Burst b;
                    b.count = count; b.pos = src.patch; b.pos_jit = glm::vec3(0.14f);
                    // (many thin puffs that run into each other: thirty a second, each a good deal denser, were dots)
                    b.vel = src.throw_vel; b.vel_jit = 0.45f; b.cone = 0.13f; b.speed_jit = 0.35f;
                    b.size = 0.62f; b.size_jit = 0.5f; b.life = 3.4f; b.life_jit = 0.5f; b.opacity = 0.055f * sprite;
                    b.color = {0.91f, 0.95f, 0.98f}; b.floor_y = eng.launch_pad_.y;
                    gpup::emit(b);
                }
            }
        }
    }

    // Smoke trail: the exhaust left behind in the air (below ~45 km), a sample every 0.12 s.
    R.trail_acc += dt;
    if (at_home && R.thr_vis > 0.2f && flying && R.alt < 45000.0f && R.warp < 1.5f && R.trail_acc > 0.12f) {
        R.trail_acc = 0.0f;
        const glm::dvec3 ex = R.pos - glm::dvec3(R.axis) * 6.0;
        // (how much smoke: all engines on the way up, a few for the landing)
        R.trail.push_back({ glm::vec3(ex), now, R.alt, glm::vec3(-R.axis) * (30.0f * glm::clamp(float(S.throttle) * 1.6f, 0.12f, 1.0f)) });
        if (R.trail.size() > 700) R.trail.erase(R.trail.begin(), R.trail.begin() + 100);
    }
    while (!R.trail.empty() && now - R.trail.front().t > 82.0f) R.trail.erase(R.trail.begin());

    // Clouds round the pad: while the engines burn close to the ground.
    const float near_ground = glm::clamp(1.0f - (float(R.pos.y) - (eng.launch_pad_.y + kMountTop)) / 500.0f, 0.0f, 1.0f);
    const bool blasting = R.thr_vis > 0.05f && near_ground > 0.0f && (R.stage == 1 || flying);
    if (blasting) {
        if (R.pad_smoke_t0 < 0.0f || now - R.pad_smoke_end > 25.0f) R.pad_smoke_t0 = now;
        R.pad_smoke_end = now;
        R.pad_smoke_k = std::min(1.0f, R.pad_smoke_k + dt * 0.5f * R.thr_vis * near_ground);
    } else {
        R.pad_smoke_k = std::max(0.0f, R.pad_smoke_k - dt / 45.0f);
    }
    // The local fluid grids take the deflected blast. High-speed particles
    // connect the nozzles to the pad and carry exhaust beyond the grids.
    bool pad_grid=false;
    const float pad_range=glm::distance(eye,eng.launch_pad_);
    const float blend=glm::smoothstep(240.f,420.f,pad_range);
    if (at_home && gpup::on() && gpup::smoke_quality()>0 && blend<1.f &&
        (blasting || R.pad_smoke_t0>=0.f)) {
        pad_grid=rocket_exhaust::feed(smokevol::inputs(),eng.launch_pad_,eng.wind_vel_,
            blasting ? R.thr_vis*near_ground*(1.f-blend) : 0.f,
            float(R.pos.y)-eng.launch_pad_.y-kMountTop,now,now-R.pad_smoke_end);
    }
    if (blasting && at_home && gpup::on()) {
        // Keep the high-speed core and distant skirts outside the grids.
        const float k = R.thr_vis * near_ground * (pad_grid ? .42f+.58f*blend : 1.f);
        static float acc = 0.0f;
        if (const uint32_t n = gpup::take_rate(acc, 260.0f * k, dt)) {
            gpup::Burst b; b.kind = gpup::Exhaust; b.count = n;
            b.pos = glm::vec3(R.pos - glm::dvec3(R.axis) * 5.0); b.pos_jit = glm::vec3(2.0f);
            b.vel = -R.axis * 70.0f; b.cone = 0.93f; b.speed_jit = 0.4f; b.vel_jit = 6.0f;
            b.size = 3.0f; b.size_jit = 0.35f; b.life = 24.0f; b.life_jit = 0.3f;
            b.color = glm::vec3(0.90f, 0.89f, 0.87f); b.opacity = 0.30f;
            b.floor_y = eng.launch_pad_.y;
            gpup::emit(b);
        }
    }

    // Sound: the roar, by distance (none above the air), and the ground shaking near the pad.
    if (eng.audio_) {
        const float air = 1.0f - glm::smoothstep(40000.0f, 70000.0f, R.alt);
        float vol = R.thr_vis * air * 2.4f / (1.0f + std::pow(dist / 260.0f, 1.25f));
        if (R.stage == 2 && R.warp > 1.5f) vol = 0.0f;
        vol = std::min(vol, 1.6f);
        const glm::vec3 sp = eye + glm::normalize(glm::vec3(R.pos - glm::dvec3(eye)) + glm::vec3(0.0f, 1e-3f, 0.0f)) * std::min(dist, 60.0f);
        if (vol < 0.004f) {
            for (auto& h : R.voice) if (h) { eng.world_sound_->stop_voice(h, 0.6f); h = 0; }
        } else {
            for (int i = 0; i < 2; ++i) {
                if (!R.voice[i] || !eng.world_sound_->voice_playing(R.voice[i])) {
                    const bool second = (i == 1 && R.voice[1] == 0);
                    R.voice[i] = eng.world_sound_->play_tracked(ClipID::RocketRoar, sp, vol, 1.0f, second ? 4.0f : 0.0f);
                } else {
                    eng.world_sound_->set_voice(R.voice[i], sp, vol);
                }
            }
        }
        cam_shake::hold(eng.view_shake_, cam_shake::trauma_of_rumble(R.thr_vis * air * 0.55f / (1.0f + std::pow(dist / 180.0f, 2.0f))));      // (engine/cam_shake.h: the one shake of the view)
    }
}

// ------------------------------------------------------------------ multiplayer
// The rocket on every machine: the flight is a fixed-step simulation (engine/rocket_sim.h) that
// gives the same flight everywhere from the same lift-off, so only its clock travels. The machine
// whose button was pressed sends Event::Rocket (reliable) at once and every 2 s while it counts or
// flies: the stage, the seconds left of the count or the seconds of flight, and the time warp.
// Another machine starts its count there, or - joined late, or behind / ahead by more than the
// link explains - brings its own simulation to that moment (stepped forward; from lift-off
// again if it is ahead). VIBE_LOG_ROCKET_NET=1 logs every word sent and received.
void RocketCity::rocket_net_send() {
    Rocket& R = eng.rocket_;
    R.net_sync_t = 2.0f;
    if (!eng.net_ || !R.net_owner || (R.stage != 1 && R.stage != 2)) return;
    net::Event e{};
    e.kind = net::Event::Rocket; e.from = eng.net_->id();
    e.a[0] = float(R.stage);
    e.a[1] = R.stage == 1 ? R.countdown : float(R.sim.t + R.acc);
    e.a[2] = R.warp;
    e.b[0] = R.clearance_hold ? 1.f : 0.f;
    eng.net_->send_event(e);
    static const bool lg = std::getenv("VIBE_LOG_ROCKET_NET") != nullptr;
    if (lg) log::infof("[rocket] net: sent stage %d, %.2f s, warp %.1f", R.stage, double(e.a[1]), double(e.a[2]));
}

void RocketCity::rocket_net_event(const net::Event& e) {
    if (!eng.launch_site_placed_) return;
    Rocket& R = eng.rocket_;
    RocketSim& S = R.sim;
    const int stage = int(std::lround(e.a[0]));
    const float val = e.a[1], warp = e.a[2];
    if (!std::isfinite(val) || !std::isfinite(warp) || val < 0.0f || val > 1.0e6f || (stage != 1 && stage != 2)) return;
    static const bool lg = std::getenv("VIBE_LOG_ROCKET_NET") != nullptr;
    if (R.net_owner) return;                         // (both pressed: each keeps its own; the first word wins on the others)
    const bool on_mount = R.stage == 0 && (S.phase == RocketSim::Pad || S.phase == RocketSim::Landed);
    if (stage == 1) {
        if (!(on_mount || (R.stage == 1 && R.net_from == e.from))) return;
        if (R.stage == 0) {
            if (eng.audio_) eng.world_sound_->play_at(ClipID::Beep, eng.launch_button_, 0.8f, 0.0f, 0.0f);
            if (eng.net_) eng.sys<MultiplayerSys>().mp_feed(eng.net_->name_of(e.from) + " started the rocket's count");
            log::infof("[rocket] the count, from another player: T-%.1f", double(val));
        }
        R.stage = 1; R.countdown = val; R.beep_at = std::clamp(int(std::ceil(val)), 1, 10);
        R.clearance_hold = e.b[0]==1.f && val==launch_alarm::ignition;
        if (R.clearance_hold) R.net_sync_t=5.f;
        R.net_from = e.from;
        if (lg) log::infof("[rocket] net: count %.2f s from %u", double(val), e.from);
        return;
    }
    R.clearance_hold=false;
    // In flight. (about a tenth of a second on the way: at the flight's warp)
    const double target = double(val) + 0.1 * double(std::max(warp, 1.0f));
    const double tol = 0.5 + 0.6 * double(std::max(warp, R.warp));
    bool from_start = false;
    if (R.stage != 2) {
        if (R.stage == 3 && R.net_from != e.from) return;          // (ours was lost; this is somebody else's)
        from_start = true;
    } else if (S.t > target + tol) from_start = true;               // ahead: from the lift-off again
    else if (S.t > target - tol) { R.net_from = e.from; return; }   // in step
    if (from_start) {
        S.reset(S.rs);
        S.liftoff();
        R.stage = 2; R.trail.clear();
        R.thr_vis = std::max(R.thr_vis, 0.5f);
        log::infof("[rocket] the flight, from another player: joined at T+%.1f s", target);
    }
    int steps = 0;
    while (S.t < target && S.phase != RocketSim::Landed && S.phase != RocketSim::Crashed && steps < 400000) { S.step(); ++steps; }
    R.px = S.x; R.py = S.y; R.pux = S.ux; R.puy = S.uy;
    R.acc = 0.0; R.warp = std::clamp(warp, 1.0f, 60.0f);
    R.first = true;                                                   // (no motion vectors across the jump)
    R.net_from = e.from;
    if (lg) log::infof("[rocket] net: flight at T+%.2f s (asked %.2f, %d steps%s)", S.t, target, steps, from_start ? ", from lift-off" : "");
}

// The rocket as the camera sees it: its transform, or `false` when it is out of sight.
bool RocketCity::rocket_view(glm::dvec3 pos, glm::vec3 axis, glm::vec3 eye, glm::mat4& model, float& scale, glm::vec3* rel_out) const {
    const glm::dvec3 rel = pos - glm::dvec3(eye);
    const double d = glm::length(rel);
    scale = 1.0f;
    glm::vec3 at = glm::vec3(pos);
    const double lim = 0.9 * double(eng.object_far_);
    if (d > lim) {
        // Behind the planet? (a sphere through the sea, its centre straight below the pad)
        const glm::dvec3 c(double(eye.x), -RocketSim::kPlanetR, double(eye.z));        // (the planet's centre: straight below the eye)
        const glm::dvec3 dir = rel / d, oc = glm::dvec3(eye) - c;
        const double rsea = RocketSim::kPlanetR + double(eng.rt_.water_level);
        const double b = glm::dot(oc, dir), cc = glm::dot(oc, oc) - rsea * rsea;
        const double disc = b * b - cc;
        if (disc > 0.0) { const double t0 = -b - std::sqrt(disc); if (t0 > 0.0 && t0 < d) return false; }
        scale = float(lim / d);
        at = eye + glm::vec3(dir * lim);
        if (rel_out) *rel_out = glm::vec3(dir * lim);
    } else if (rel_out) {
        *rel_out = glm::vec3(rel);
    }
    const glm::vec3 y = glm::normalize(axis), z(0.0f, 0.0f, 1.0f);
    const glm::vec3 x = glm::normalize(glm::cross(y, z));
    model = glm::mat4(glm::vec4(x * scale, 0.0f), glm::vec4(y * scale, 0.0f), glm::vec4(z * scale, 0.0f), glm::vec4(at, 1.0f));
    return true;
}

void RocketCity::draw_rocket(VkCommandBuffer cmd, const glm::mat4& vp, const glm::mat4& prev_vp,
                               bool depth_only, VkPipelineLayout shadow_layout) {
    if (eng.rocket_parts_.empty() || eng.rocket_.stage == 3) return;
    const Rocket& R = eng.rocket_;
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    glm::mat4 model, prev_model; float s = 1.0f, ps = 1.0f;
    glm::vec3 rel(0.0f), prel(0.0f);
    if (!rocket_view(R.pos, R.axis, eye, model, s, &rel)) return;
    if (!rocket_view(R.prev_pos, R.prev_axis, eye, prev_model, ps, &prel)) { prev_model = model; prel = rel; }
    // Far from the origin (riding along in orbit) a float world position is metres coarse and
    // view-projection x model cancels badly: draw relative to the eye instead.
    const bool far_eye = !shadow_layout && glm::length(eye) > 20000.0f;
    glm::mat4 mvp_rel(1.0f), pmvp_rel(1.0f);
    if (far_eye) {
        const glm::mat4 vr = eng.current_frame_view_.proj * glm::mat4(glm::mat3(eng.current_frame_view_.view));
        glm::mat4 m = model, pm = prev_model;
        m[3] = glm::vec4(rel, 1.0f); pm[3] = glm::vec4(prel, 1.0f);
        mvp_rel = vr * m; pmvp_rel = vr * pm;
    }
    if (shadow_layout && s < 1.0f) return;               // (a far proxy casts no shadow here)
    if (s < 1.0f) {
        // Landscape in the way? March the line of sight over the ground the CPU knows.
        const glm::vec3 to = glm::vec3(R.pos - glm::dvec3(eye));
        const float d = glm::length(to);
        const glm::vec3 dir = to / d;
        const float reach = std::min(d, 12000.0f);
        for (float t = 60.0f; t < reach; t += 40.0f + t * 0.03f) {
            const glm::vec3 p = eye + dir * t;
            if (p.y > 400.0f && dir.y > 0.0f) break;
            if (p.y < eng.sample_terrain_height(p.x, p.z)) return;
        }
    }
    const bool tex_on = eng.rt_.textures_enabled;
    const float night = 1.0f - glm::smoothstep(4.0f, 16.0f, eng.rt_.sun_pitch_deg);
    VkDeviceSize off = 0;
    for (size_t i = 0; i < eng.rocket_parts_.size(); ++i) {
        const CastleMeshGpu& g = eng.rocket_parts_[i];
        vkCmdBindVertexBuffers(cmd, 0, 1, &g.mesh.vertex_buffer, &off);
        vkCmdBindIndexBuffer(cmd, g.mesh.index_buffer, 0, VK_INDEX_TYPE_UINT32);
        if (shadow_layout) {
            const glm::mat4 mvp = vp * model;
            vkCmdPushConstants(cmd, shadow_layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4), &mvp);
        } else {
            PushConstants pc{};
            pc.mvp = far_eye ? mvp_rel : vp * model;
            pc.model = model;
            pc.prev_mvp = far_eye ? pmvp_rel : prev_vp * prev_model;
            pc.grass_params = glm::vec4(-1.0f, 0.0f, 0.0f, -1.0f);      // static-mesh mode, vertex UVs, flat
            if (!depth_only) {
                pc.color = glm::vec4(tex_on ? g.tint : g.fallback, 1.0f);
                pc.tex_params = tex_on ? glm::vec4(float(g.tex_albedo), float(g.tex_normal), 1.0f, 0.0f) : glm::vec4(-1.0f, -1.0f, 1.0f, 0.0f);
                glm::vec3 em(0.0f);
                if (eng.rocket_part_glow_[i]) em = glm::vec3(9.0f, 5.0f, 2.2f) * R.thr_vis;             // the bells' insides
                // Entry: the air in front of the engines glows; so does the skirt.
                const float heat = R.stage == 2 ? float(glm::clamp(R.sim.heat, 0.0, 1.0)) : 0.0f;
                if (heat > 0.02f && R.sim.phase == RocketSim::Entry) em += glm::vec3(2.2f, 0.7f, 0.25f) * heat * 0.25f;
                // far away a lit rocket is a point of light: keep it visible by day and night
                if (s < 0.2f) em += glm::vec3(pc.color) * glm::mix(0.6f, 0.05f, night);
                pc.emissive = glm::vec4(em, 0.0f);
            }
            vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
        }
        vkCmdDrawIndexed(cmd, g.mesh.index_count, 1, 0, 0, 0);
    }
}

// Exhaust, smoke and glow, as ribbons for the FX pass (fx.cpp render_fx).
void RocketCity::rocket_build_fx(glm::vec3 eye, float px_ang, std::vector<RocketFxStrip>& strips,
                                   std::vector<RocketFxFlash>& flashes) const {
    if (!eng.launch_site_placed_) return;
    const Rocket& R = eng.rocket_;
    const float now = static_cast<float>(glfwGetTime());
    const float lim = 0.9f * eng.object_far_;
    // A point as the camera sees it (far points are pulled in along the line of sight).
    auto see = [&](glm::dvec3 p, float& s) {
        const glm::dvec3 rel = p - glm::dvec3(eye);
        const double d = glm::length(rel);
        s = d > double(lim) ? float(double(lim) / d) : 1.0f;
        return eye + glm::vec3(rel * double(s));
    };
    auto min_w = [&](glm::vec3 p, float w, float px) { return std::max(w, glm::distance(p, eye) * px_ang * px); };

    glm::mat4 model; float rs = 1.0f;
    const bool seen = R.stage != 3 && rocket_view(R.pos, R.axis, eye, model, rs);

    // ---- the exhaust ----
    if (seen && R.thr_vis > 0.01f) {
        const float k = R.thr_vis;
        const float vac = glm::smoothstep(8000.0f, 60000.0f, R.alt);            // the plume opens out as the air thins
        const float flick = 1.f + .023f * std::sin(now*12.f) + .014f * std::sin(now*20.f);
        float s0;
        const glm::vec3 e0 = see(R.pos - glm::dvec3(R.axis), s0);
        const glm::vec3 back = -R.axis;
        const float len = (65.f + 150.f * vac) * k * flick * s0;
        // The narrow engine jets merge into a single expanding mixing layer.
        // Kind 17 carries distance along the plume in the strip's first texture coordinate.
        RocketFxStrip plume; plume.kind = 17; plume.tint = glm::vec3(k,vac,0);
        constexpr int segments=20;
        plume.p.reserve(segments+1); plume.w.reserve(segments+1); plume.a.reserve(segments+1);
        for (int i=0; i<=segments; ++i) {
            const float u = float(i)/segments;
            const glm::vec3 p = e0 + back * (len*u);
            const float spread = 4.3f + (7.5f + 35.f*vac)*u + 1.4f*glm::smoothstep(.0f,.19f,u);
            plume.p.push_back(p);
            plume.w.push_back(min_w(p,spread*s0,1.3f));
            plume.a.push_back(u);
        }
        strips.push_back(std::move(plume));
        if (glm::distance(eye,e0)<550.f && k>.04f) {
            const glm::vec3 ref = std::abs(back.y)>.9f ? glm::vec3(1,0,0) : glm::vec3(0,1,0);
            const glm::vec3 x=glm::normalize(glm::cross(back,ref)), z=glm::cross(back,x);
            for (int i=0;i<8;i++) {
                const float a = float(i)*.78539816f;
                const glm::vec3 offset = (x*std::cos(a)+z*std::sin(a))*(2.85f*s0);
                const float jet = std::min(len, (10.f+std::sin(17.f*now+3.f*a))*s0);
                RocketFxStrip nozzle; nozzle.kind=1; nozzle.tint=glm::vec3(.46f,.66f,1.f);
                nozzle.p = {e0+offset,e0+.94f*offset+back*(jet*.29f),e0+.8f*offset+back*jet};
                nozzle.w = {.53f*s0,.82f*s0,1.12f*s0};
                nozzle.a = {.24f*k,.15f*k,0.f};
                strips.push_back(std::move(nozzle));
            }
        }
        flashes.push_back({e0 + back*(2.f*s0),min_w(e0,7.f*s0,3.f),
                           glm::vec3(1.f,.57f,.24f)*(.52f*k*flick)});
    }
    // ---- entry: a streak of glowing air ----
    if (seen && R.stage == 2 && R.sim.phase == RocketSim::Entry && R.sim.heat > 0.02) {
        const float h = float(glm::clamp(R.sim.heat, 0.0, 1.0));
        float s0;
        const glm::vec3 e0 = see(R.pos, s0);
        const glm::vec3 vdir = glm::normalize(glm::vec3(float(R.sim.vx), float(R.sim.vy), 0.0f));
        RocketFxStrip st; st.kind = 1; st.tint = glm::vec3(1.0f, 0.55f, 0.25f);
        const float len = (400.0f + 2600.0f * h) * s0;
        for (int i = 0; i <= 8; ++i) {
            const float f = float(i) / 8.0f;
            const glm::vec3 p = e0 - vdir * (len * f) + vdir * (20.0f * s0);
            st.p.push_back(p);
            st.w.push_back(min_w(p, (9.0f + 40.0f * f) * s0, 2.0f + 3.0f * h));
            st.a.push_back(1.5f * h * (1.0f - f) * (1.0f - f));
        }
        strips.push_back(std::move(st));
        flashes.push_back({ e0 + vdir * (30.0f * s0), min_w(e0, 34.0f * s0, 5.0f + 7.0f * h), glm::vec3(1.0f, 0.7f, 0.45f) * (1.5f * h) });
    }
    // ---- the smoke trail ----
    const bool fx_home = globe::current().home;
    if (fx_home && R.trail.size() >= 2) {
        RocketFxStrip st; st.kind = 18; st.tint = glm::vec3(0.93f, 0.92f, 0.90f);
        st.p.reserve(R.trail.size()); st.w.reserve(R.trail.size()); st.a.reserve(R.trail.size());
        for (const auto& tp : R.trail) {
            const float age = now - tp.t;
            const float thin = 1.0f - glm::smoothstep(20000.0f, 45000.0f, tp.alt);
            const float amt = glm::length(tp.v) / 30.0f;             // 0.12 .. 1
            // the exhaust is thrown back, slows in the air, drifts with the wind and spreads
            const glm::vec3 wp = rocket_exhaust::transport(tp.p,tp.v,eng.wind_vel_,age,tp.alt);
            float s;
            const glm::vec3 p = see(glm::dvec3(wp), s);
            st.p.push_back(p);
            // (about half as wide as it was: at a minute old the trail was 400 m across. And it has
            // thinned to nothing by the time its oldest samples are dropped - the tail used to be
            // cut off, still a fifth opaque, twelve seconds of trail at a time.)
            st.w.push_back(min_w(p, (6.0f + 9.0f * std::sqrt(age) + 0.25f * age) * (0.35f + 0.65f * amt) * s, 1.0f));
            const float life = glm::clamp(1.0f - age / 80.0f, 0.0f, 1.0f);
            // (what is blown down to the apron bends away along it: too sharply for so broad a ribbon, which folded over itself there. The pad's own clouds are there)
            const float clear = glm::smoothstep(0.0f, 1.0f, (wp.y - eng.launch_pad_.y) / (6.0f + 9.0f * std::sqrt(age)));
            st.a.push_back(life * life * std::min(1.0f, age * 1.5f) * (0.25f + 0.75f * thin) * (0.3f + 0.7f * amt) * 0.95f * clear);
        }
        strips.push_back(std::move(st));
    }
    // ---- clouds round the pad ----
    if (fx_home && R.pad_smoke_k > 0.005f && R.pad_smoke_t0 >= 0.0f && !gpup::on()) {     // (GPU particles: tick_rocket's exhaust makes them)
        const float age = now - R.pad_smoke_t0;                // since the engines lit
        const float fade = R.pad_smoke_k;
        const glm::vec3 c = eng.launch_pad_ + glm::vec3(0.0f, 1.5f, 0.0f);
        const int kJets = 12;
        for (int j = 0; j < kJets; ++j) {
            const float a = 6.2831853f * (float(j) + 0.37f * hash1(float(j) * 5.3f)) / float(kJets);
            const glm::vec3 dir(std::cos(a), 0.0f, std::sin(a));
            const float reach = (60.0f + 60.0f * hash1(float(j) + 9.0f)) * (1.0f - std::exp(-age * 0.22f)) + 14.0f;
            RocketFxStrip st; st.kind = 0; st.tint = glm::vec3(0.90f, 0.89f, 0.87f);
            const int n = 9;
            for (int i = 0; i <= n; ++i) {
                const float f = float(i) / float(n);
                const float r = 9.0f + reach * f;
                const float billow = std::sin(now * 0.7f + float(j) * 2.1f + f * 5.0f);
                const float up = (3.0f + 26.0f * f * f) * (1.0f - std::exp(-age * 0.15f)) + 2.5f * billow * f;
                float s;
                const glm::vec3 p = see(glm::dvec3(c + dir * r + glm::vec3(0.0f, up, 0.0f) + eng.wind_vel_ * (0.15f * age * f)), s);
                st.p.push_back(p);
                st.w.push_back((7.0f + 24.0f * f + 1.5f * billow) * s * (0.6f + 0.4f * std::min(1.0f, age * 0.3f)));
                st.a.push_back(fade * (i == 0 ? 0.0f : 1.0f) * (1.0f - f * f) * 0.95f);       // (thins to nothing at the tip)
            }
            strips.push_back(std::move(st));
        }
        // the column standing over the mount
        RocketFxStrip st; st.kind = 0; st.tint = glm::vec3(0.88f, 0.87f, 0.85f);
        for (int i = 0; i <= 6; ++i) {
            const float f = float(i) / 6.0f;
            float s;
            const glm::vec3 p = see(glm::dvec3(c + glm::vec3(0.0f, f * 55.0f * (1.0f - std::exp(-age * 0.12f)), 0.0f) + eng.wind_vel_ * (0.4f * age * f * f)), s);
            st.p.push_back(p); st.w.push_back((24.0f + 16.0f * f) * s); st.a.push_back(fade * (1.0f - f) * 0.8f);
        }
        strips.push_back(std::move(st));
    }
}

// ------------------------------------------------------------------ HUD
void RocketCity::draw_rocket_hud() {
    if (!eng.launch_site_placed_) return;
    const Rocket& R = eng.rocket_;
    const RocketSim& S = R.sim;
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    const float s = glm::clamp(H / 1080.0f, 0.6f, 2.5f);
    ImFont* fs = eng.font_hud_ ? eng.font_hud_ : ImGui::GetFont();
    ImFont* fb = eng.font_hud_big_ ? eng.font_hud_big_ : ImGui::GetFont();
    const ImU32 kDim = hud::kSoft, kWhite = hud::kText;      // (the look: ui/hud_style.h)
    auto text = [&](ImFont* f, float px, ImVec2 p, ImU32 col, const char* t) { hud::text(dl, f, px, p, col, t); };
    auto centred = [&](ImFont* f, float px, float cx, float y, ImU32 col, const char* t) {
        const ImVec2 sz = f->CalcTextSizeA(px, 1e9f, 0.0f, t);
        text(f, px, ImVec2(cx - sz.x * 0.5f, y), col, t);
    };
    const float now = static_cast<float>(glfwGetTime());
    char buf[96];

    // The prompt at the button.
    if (eng.state_ == State::Playing && R.stage == 0 && rocket_button_in_reach()) {
        hud::key_prompt(dl, fs, s, W * 0.5f, H * 0.62f, eng.sys<HudSys>().bind_label(Action::Use).c_str(), "LAUNCH");      // (the key or the controller's button it is bound to: menu, Controls)
    }
    // The count.
    if (R.stage == 1) {
        const int n = std::max(0, int(std::ceil(R.countdown)));
        std::snprintf(buf, sizeof(buf), "T-%d", n);
        const float pulse = 1.0f + 0.08f * (1.0f - glm::fract(R.countdown));
        centred(fb, 120.0f * s * pulse, W * 0.5f, H * 0.16f, R.countdown < 3.0f ? hud::kBad : kWhite, buf);
        centred(fs, 24.0f * s, W * 0.5f, H * 0.16f + 132.0f * s, R.clearance_hold ? hud::kBad : kDim,
                R.clearance_hold ? "HOLD  /  CLEARING LAUNCH PAD" : R.countdown < 3.0f ? "IGNITION" : "LAUNCH SEQUENCE");
        centred(fs, 19.0f * s, W * 0.5f, H * 0.16f + 166.0f * s, kDim, R.cam ? "C   BACK TO THE GROUND" : "C   ROCKET CAMERA");
        return;
    }
    const bool show = R.stage == 2 || (R.stage != 1 && R.landed_t > 0.0f && now - R.landed_t < 14.0f);
    if (!show) return;

    // Mission panel (top right): phase, clock, and the flight's numbers.
    const float x1 = W - 34.0f * s, x0 = x1 - 400.0f * s, y0 = 150.0f * s, y1 = y0 + 318.0f * s;
    hud::panel(dl, ImVec2(x0, y0), ImVec2(x1, y1), s);
    const int ph = R.stage == 3 ? int(RocketSim::Crashed) : int(S.phase);
    text(fs, 26.0f * s, ImVec2(x0 + 18.0f * s, y0 + 14.0f * s), ph == RocketSim::Crashed ? hud::kBad : kDim, phase_name(ph));
    const int tt = int(S.t);
    std::snprintf(buf, sizeof(buf), "T+%02d:%02d:%02d", tt / 3600, (tt / 60) % 60, tt % 60);
    text(fb, 44.0f * s, ImVec2(x0 + 18.0f * s, y0 + 44.0f * s), kWhite, buf);
    if (R.warp > 1.05f) {
        std::snprintf(buf, sizeof(buf), "TIME x%d", int(R.warp + 0.5f));
        const ImVec2 sz = fs->CalcTextSizeA(20.0f * s, 1e9f, 0.0f, buf);
        text(fs, 20.0f * s, ImVec2(x1 - 18.0f * s - sz.x, y0 + 18.0f * s), kDim, buf);
    }
    auto row = [&](int i, const char* k, const char* v) {
        const float y = y0 + 104.0f * s + float(i) * 30.0f * s;
        text(fs, 19.0f * s, ImVec2(x0 + 18.0f * s, y + 3.0f * s), kDim, k);
        const ImVec2 sz = fs->CalcTextSizeA(25.0f * s, 1e9f, 0.0f, v);
        text(fs, 25.0f * s, ImVec2(x0 + 222.0f * s - sz.x + 30.0f * s, y), kWhite, v);
    };
    if (S.alt < 10000.0) std::snprintf(buf, sizeof(buf), "%.0f m", std::max(S.alt, 0.0)); else std::snprintf(buf, sizeof(buf), "%.1f km", S.alt / 1000.0);
    row(0, "ALTITUDE", buf);
    std::snprintf(buf, sizeof(buf), "%.0f km/h", S.speed * 3.6);
    row(1, "SPEED", buf);
    const double dr = std::abs(S.downrange());
    if (dr < 10000.0) std::snprintf(buf, sizeof(buf), "%.0f m", dr); else std::snprintf(buf, sizeof(buf), "%.0f km", dr / 1000.0);
    row(2, "FROM THE PAD", buf);
    std::snprintf(buf, sizeof(buf), "%.1f g", S.gload);
    row(3, "LOAD", buf);
    std::snprintf(buf, sizeof(buf), "%.1f %%", S.propellant() * 100.0);
    row(4, "PROPELLANT", buf);
    std::snprintf(buf, sizeof(buf), "%d %%", int(S.throttle * 100.0 + 0.5));
    row(5, "THRUST", buf);
    // The planet and where the rocket is round it (the pad on top).
    {
        const float cx = x1 - 70.0f * s, cy = y0 + 196.0f * s, pr = 44.0f * s;
        dl->AddCircleFilled(ImVec2(cx, cy), pr, IM_COL32(28, 52, 84, 230), 48);
        dl->AddCircle(ImVec2(cx, cy), pr, IM_COL32(120, 170, 220, 200), 48, 1.5f * s);
        dl->AddCircle(ImVec2(cx, cy), pr * float((RocketSim::kPlanetR + RocketSim::kOrbitAlt) / RocketSim::kPlanetR) + 3.0f * s,
                      IM_COL32(255, 255, 255, 50), 48, 1.0f * s);
        dl->AddTriangleFilled(ImVec2(cx, cy - pr - 1.0f * s), ImVec2(cx - 4.0f * s, cy - pr - 9.0f * s), ImVec2(cx + 4.0f * s, cy - pr - 9.0f * s), kWhite);
        const float a = float(S.angle());
        const float rr = pr * float((RocketSim::kPlanetR + std::max(S.alt, 0.0)) / RocketSim::kPlanetR) + 3.0f * s * float(std::min(S.alt / RocketSim::kOrbitAlt, 1.0));
        dl->AddCircleFilled(ImVec2(cx + std::sin(a) * rr, cy - std::cos(a) * rr), 4.0f * s, kWhite, 12);
    }
    if (R.stage == 0 && S.phase == RocketSim::Landed)
        centred(fs, 22.0f * s, (x0 + x1) * 0.5f, y1 - 34.0f * s, kWhite, "BACK ON THE MOUNT");
    else if (R.stage == 2)
        centred(fs, 19.0f * s, (x0 + x1) * 0.5f, y1 - 30.0f * s, kDim, R.cam ? "C   BACK TO THE GROUND" : "C   ROCKET CAMERA");
}

}  // namespace vibe
