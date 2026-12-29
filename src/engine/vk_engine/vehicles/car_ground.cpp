// A car on the ground: the height under it, how it settles, where it is set down, the ground patches given to the physics.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/sector_tunnel.h"
#include "engine/resource.h"
#include "engine/road_walk.h"
#include "engine/sector_roads.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/trails.h"

namespace vibe {
namespace {

constexpr int   kPatchN = vehicle_ground::samples;
constexpr float kPatchCell = vehicle_ground::spacing;
}  // namespace

// A car standing somewhere, not simulated: its parts where they would be at rest.
void CarGroundSys::jeep_park(JeepState& J, glm::vec3 pos, float yaw) {
    J.st = PhysicsWorld::VehicleState{};
    J.st.body = glm::translate(glm::mat4(1.0f), pos) * glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    for (int i = 0; i < 4; ++i) J.st.wheel[i] = J.st.body * glm::translate(glm::mat4(1.0f), J.wheel_pos[i]);
    J.body_prev = J.st.body;
    J.posed = true;
    eng.sys<CarSeatsSys>().jeep_place(J, J.st, 0.0f);
}

// WHAT A WHEEL STANDS ON at (x, z): the same ground the simulated car's physics is given
// (jeep_feed_world) - inside the home tile its own heightfield, outside the world's formula with
// the road's shelf and crown; a paved place (drive_pads_) and the kerb round it; a bridge's deck.
// Cars that are placed rather than simulated (the NPC traffic, a car standing where it was left,
// one that is struck and slides) stand on this too, so that they are neither in the road nor
// over it (2026-11-27: the NPC cars took their height from the course's centre line, which runs
// in 20 m pieces and knows nothing of a bridge's deck or a region's ground).
float CarGroundSys::car_ground(float x, float z) const {
    float gh = (std::abs(x) < 1022.0f && std::abs(z) < 1022.0f) ? eng.sample_terrain_height(x, z) : sector_roads::near_tubes().ground(x, z, world_ground_height(x, z, eng.rt_.water_level, 9));
    for (const DrivePad& p : eng.drive_pads_) {
        const float dx = std::max({ p.x0 - x, x - p.x1, 0.0f }), dz = std::max({ p.z0 - z, z - p.z1, 0.0f });
        const float d = std::sqrt(dx * dx + dz * dz);
        if (d > 1.5f) continue;
        const float t = glm::clamp((x - p.x0) / std::max(p.x1 - p.x0, 0.01f), 0.0f, 1.0f);
        gh = std::max(gh, glm::mix(glm::mix(p.h0, p.h1, t), gh, d / 1.5f));
    }
    if (float dh = 0.0f; highway::deck(x, z, dh)) gh = std::max(gh, dh);
    if (float rh = 0.0f; sector_road_floor().floor(x, z, rh)) gh = std::max(gh, rh);      // (a hosted place's road)
    if (float rh = 0.0f; ramp_gore_at(x, z, rh)) gh = std::max(gh, rh);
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
float CarGroundSys::people_ground(float x, float z) const {
    float gh = (std::abs(x) < 1022.0f && std::abs(z) < 1022.0f) ? eng.sample_terrain_height(x, z) : sector_roads::near_tubes().ground(x, z, world_ground_height(x, z, eng.rt_.water_level, 9));
    const float land = gh;
    for (const DrivePad& p : eng.drive_pads_) {
        const float dx = std::max({ p.x0 - x, x - p.x1, 0.0f }), dz = std::max({ p.z0 - z, z - p.z1, 0.0f });
        if (std::max(dx, dz) > 0.25f) continue;
        const float t = glm::clamp((x - p.x0) / std::max(p.x1 - p.x0, 0.01f), 0.0f, 1.0f);
        gh = std::max(gh, glm::mix(p.h0, p.h1, t));
    }
    if (float dh = 0.0f; highway::deck(x, z, dh) && dh < land + 1.2f) gh = std::max(gh, dh);
    // (a road's pavement - engine/road_walk.h Floor, laid by bridges.cpp place_road_walks: the kerb and the footway as drawn)
    if (float wh = 0.0f; road_floor_at(x, z, wh)) gh = std::max(gh, wh);
    // (a walking trail's plank bridge or stepping stones over a brook: engine/trails.h)
    if (float th = 0.0f; globe::current().home && trails::over_at(trails::home_overs(), x, z, th)) gh = std::max(gh, th);
    return eng.npc_ ? eng.npc_->bus_floor({x,z},gh) : gh;
}

// A car standing on that ground at (pos.x, pos.z), turned by `yaw` (as jeep_park): the ground is
// found under each of its four wheels, and the body lies on the plane through them - height,
// pitch along it and roll across it. `tilt` (if given) gets (pitch, roll) in radians.
glm::mat4 CarGroundSys::car_on_ground(const JeepState& J, glm::vec3 pos, float yaw, glm::vec2* tilt) const {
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
void CarGroundSys::car_settle(JeepState& J, glm::vec3 pos, float yaw) {
    jeep_park(J, pos, yaw);
    J.st.body = car_on_ground(J, pos, yaw);
    for (int i = 0; i < 4; ++i) J.st.wheel[i] = J.st.body * glm::translate(glm::mat4(1.0f), J.wheel_pos[i]);
    J.body_prev = J.st.body;
    eng.sys<CarSeatsSys>().jeep_place(J, J.st, 0.0f);
}

// The simulated car: made in the physics where it stands.
void CarGroundSys::jeep_spawn() {

    JeepState& J = *eng.jeep_;
    if (!J.loaded || !eng.physics_ || !(eng.launch_site_placed_ || res::no_level())) return;
    if (!J.posed) return;
    PhysicsWorld::VehicleDesc d = J.tune;
    const glm::vec3 p(J.st.body[3]);
    const glm::vec3 f0 = -glm::vec3(J.st.body[2]);
    d.position = p + glm::vec3(0.0f, 0.12f, 0.0f);
    d.yaw = std::atan2(-f0.x, -f0.z);
    J.spawned = eng.physics_->vehicle_create(d) != 0;
    // (a car with dents is made with them: its cage starts in its bent shape, standing still - car_damage.cpp)
    if (J.spawned && eng.cdmg_ && eng.physics_->vehicle_is_cage())
        if (auto* C = eng.cdmg_->car(J, false)) {
            std::vector<float> rest;
            for (const auto& b : C->st.cage.beams) rest.push_back(b.rest);
            eng.physics_->vehicle_set_cage_shape(rest, C->st.cage.pos);
        }
    J.patch_valid = false; J.patch_centre = glm::vec2(1e9f); J.obst_centre = glm::vec2(1e9f);
    if (J.spawned) {
        eng.physics_->vehicle_state(J.st);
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
            float gh = (std::abs(x) < 1022.0f && std::abs(z) < 1022.0f) ? 1e30f : sector_roads::near_tubes().ground(x, z, world_ground_height(x, z, wl, 9));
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
            if (float dh = 0.0f; gh < 1e29f && ramp_gore_at(x, z, dh)) gh = std::max(gh, dh);       // (the paving between two ramps)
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
                                      E.drive_pads_.size(), E.sys<PackagesSys>().pkg_lists_gen()};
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

void CarGroundSys::jeep_feed_world() {
    JeepState& J = *eng.jeep_;
    const glm::vec3 pos(J.st.body[3]);
    const glm::vec2 p2(pos.x, pos.z);
    // -- the ground patch --
    const auto covered = [&](glm::vec2 c) { return vehicle_ground::covers(c,p2); };
    const glm::vec2 c = glm::round(p2 / 16.f) * 16.f;
    const int line = highway::on_line(pos.x,pos.z,pos.y);
    const vehicle_ground::Source want{c,line,eng.rt_.water_level,globe::chart_serial(),
                                      eng.drive_pads_.size(),eng.sys<PackagesSys>().pkg_lists_gen()};
    // The wheels are on the road itself, not on the grid's facets over its crown (PhysicsWorld::set_road_surface). VIBE_NO_ROAD_SURFACE=1: on the grid.
    static int road_line = -1; road_line = line;
    static const bool grid_only = std::getenv("VIBE_NO_ROAD_SURFACE") != nullptr;
    if (static const PhysicsWorld* told = nullptr; told != eng.physics_.get() && !grid_only) {
        told = eng.physics_.get();
        // (and in the potholes one sees. VIBE_NO_POTHOLES=1: over them, as before 2026-12-28.)
        static const bool holes = std::getenv("VIBE_NO_POTHOLES") == nullptr;
        if (std::getenv("VIBE_LOG_POTHOLES"))      // VIBE_LOG_POTHOLES=1: where every pothole of the city's roads is, once the car is first driven
            for (const highway::Pothole& q : highway::potholes()) log::infof("[pothole] %s line %d at %.1f m: %.3f %.2f %.3f, %.0f mm deep, the road runs %.3f %.3f",
                highway::road_id(q.line).c_str(), q.line, double(q.s), double(q.at.x), double(q.at.y), double(q.at.z), double(q.deep * 1000.0f), double(q.way.x), double(q.way.y));
        eng.physics_->set_road_surface([](glm::vec3 p, float& h, glm::vec3& n, float& dip, glm::vec2& lean) {
            float a, b;
            constexpr float r = 0.30f;
            if (road_line < 0 || !highway::line_surface(road_line, p.x, p.z, h) || !highway::line_surface(road_line, p.x + r, p.z, a) || !highway::line_surface(road_line, p.x, p.z + r, b)) return false;
            n = glm::normalize(glm::vec3(h - a, r, h - b));
            if (holes) highway::pothole(road_line, p.x, p.z, dip, lean);
            return true;
        });
    }
    auto& source = eng.rg_->vehicle;
    source.check_pads(want, eng.drive_pads_);
    auto install = [&](JeepState::Patch P) {
        eng.physics_->vehicle_set_ground(std::move(P.h), kPatchN, P.org, kPatchCell);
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
        source.capture(want, eng.drive_pads_);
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
            eng.rg_->prefetch.check_pads(want, eng.drive_pads_);
            if (pre.valid() && eng.rg_->prefetch.matches(want)) {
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
    const size_t sig = eng.wv_cols_.size() * 31u + eng.world_.aabbs.size() + eng.lane_rock_cols_.size() * 7u + eng.obj_cols_.size() * 19u + size_t(eng.sys<PackagesSys>().pkg_colliders_gen()) * 131u + size_t(eng.sys<PackagesSys>().pkg_prop_gen()) * 57u;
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
        for (const auto& a : eng.wv_cols_) take(a,ObstacleMaterial::Timber);
        for (size_t i=0;i<eng.world_.aabbs.size();++i)
            // The streamed cap already supports the tyres and body.
            // A second upright box here would catch the bumper first.
            if (eng.world_.aabbs[i].round!=road_rock::boulder && !ramp_wall::walk_boxes.contains(i)) take(eng.world_.aabbs[i]);
        const auto& places = eng.sys<PackagesSys>().pkg_colliders();                      // (the place packages': package_stream.cpp)
        for (size_t i = 0; i < places.size(); ++i) if (!roadside::pole_col(i)) take(places[i]);      // (a lamp post that can fall is hw_rail_boxes')
        for (const auto& a : eng.obj_cols_) take(a);                   // (object fields: objects.cpp)
        eng.sys<RoadFurnitureSys>().hw_rail_boxes(pos, reach, ob);
        // (the rock formations are in the physics world as their own surface: rock_formations_gpu.cpp)
        if (ob.size() > 900) ob.resize(900);
        eng.physics_->vehicle_set_obstacles(ob.data(), ob.size());
    }
}

}  // namespace vibe
