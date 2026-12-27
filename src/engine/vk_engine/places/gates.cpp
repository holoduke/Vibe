// GATES THAT WORK (2026-12-02, the owner: "make gates at entrances really working. Car approaches, gate
// opens, gate closes. Real check of a car. At the airbase we need a futuristic scanner, and 2 gates, so the
// car needs to wait in a scanning area").
//
//   THE RULES    npc/gate.h: one barrier is one boom across one lane - down until a vehicle stands before
//                it, a check, up, down behind it. A lock is two of them with a bay between.
//   WHERE        the tower's gate plaza (engine/hotel_junction.h: four ticket booms each way - quick, and each
//                stays up for the next car that waits), the launch site (rocket.cpp place_parking: its
//                guards look every car over), the airbase (the booms on its island, and before them THE
//                SCANNER: a first boom, a bay under an arch, the second boom - one car at a time stands
//                between two booms that are down while a plane of light runs along it).
//   THE MODELS   tools/signal/make_gate.py -> assets/signal: boom*.mesh (hinged at its origin, lying along
//                the mesh's +z), gate_lamp_r/g.mesh, scanner.mesh, scan_ring.mesh, scan_red/green.mesh.
//   WHO STOPS    as at a red light (signals.cpp): a boom that is down is a bar on its lane - an
//                npc::Obstacle for the traffic and the commuters, a box in the one space of all vehicles for
//                the rest. It is laid only where nothing stands. The Northbank checkpoints also hold the
//                player's car until its lane has clearance (northbank::gate_boxes).
// VIBE_NO_GATES=1: no booms (the gates stand open, as before). VIBE_LOG_GATES=1: every change.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/doors.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/server_world.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/car_damage.h"
#include "engine/prop_break.h"
#include "engine/gpu_particles.h"
#include "engine/airfield.h"
#include "engine/highway.h"
#include "engine/hotel_junction.h"
#include "engine/northbank_parking.h"
#include "engine/world_places.h"
#include "engine/power_station.h"
#include "engine/log.h"
#include "npc/gate.h"
#include "npc/npc.h"
#include "npc/vehicle_space.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace vibe {

void dress_group(game::LevelMesh& m, const std::string& name);       // rocket.cpp: a model part's material

glm::vec3 places_origin_power();      // (npc_world.cpp: where the power station's model stands - the level's file)

namespace {
struct Bar {
    npc::GateBarrier g;
    const char* name = "";
    glm::mat4 hinge{1.0f};       // the boom's hinge: the boom lies along its +z, and rises about its x
    glm::vec3 bar{0.0f};         // the bar on the lane while it is down
    float     yaw = 0.0f;
    bool      barred = false;
    bool      paddock = false;
    bool clear = false;
    bool stops_car() const { return paddock && !clear && g.st!=npc::GateBarrier::Broken && g.up<.75f; }
    size_t part=0;              // scanner parts can separate two sets of arms
    float length=3.3f;
    uint32_t body=0, ground=0;
    glm::mat4 loose{1.f};
    int       last = -1;
};
struct Scan { int first = -1, second = -1; glm::mat4 at{1.0f}; size_t parts = 0; };      // parts: ring, red, green
struct Gates {
    bool tower = false, site = false, field = false, power = false, circuit = false;
    std::vector<Bar> bars;       // each boom is followed by its red and green lamps
    std::vector<Scan> scans;
};
Gates& GS() { static Gates g; return g; }
bool gates_off() { static const bool off = std::getenv("VIBE_NO_GATES") != nullptr; return off; }
}  // namespace
// VIBE_NO_STAFF_LANE=1: the airbase without its staff lane's boom and its commuters' lane (the model stays): the gate as before.
bool airfield_staff_lane_off() { static const bool off = std::getenv("VIBE_NO_STAFF_LANE") != nullptr; return off; }
namespace {
uint32_t gbar_key(size_t k) { return npc::vs_key(npc::VSys::None, 0xFFE000u + uint32_t(k)); }
}  // namespace

// Once the places stand: their barriers. (Called every step until all sites are ready.)
void DoorsSys::gates_setup() {
    Gates& G = GS();
    if (gates_off() || (G.tower && G.site && G.field && G.power && G.circuit) || !globe::current().home) return;
    auto load = [&](const char* file) {
        std::vector<CastleMeshGpu> out;
        for (auto& g : game::load_mesh_groups(file)) {
            dress_group(g.mesh, g.name);
            std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(g.mesh) };
            eng.sys<PackagesSys>().build_mesh_part_blas(one);
            out.push_back(one[0]);
        }
        if (out.empty()) log::warnf("[gates] %s missing (blender -b --python tools/signal/make_gate.py)", file);
        return out;
    };
    auto placed = [](std::vector<CastleMeshGpu> parts, const glm::mat4& M, float r) {
        const glm::vec3 o(M[3]);
        for (CastleMeshGpu& g : parts) { g.xf = g.xf_prev = M; g.bmin = o - glm::vec3(r, 2.0f, r); g.bmax = o + glm::vec3(r, 8.0f, r); }
        return parts;
    };
    // one barrier: its lane (at, dir, half width), its hinge, where its lamp stands, its boom's model
    auto add = [&](const char* name, npc::GateBarrier g, const glm::mat4& hinge, glm::vec3 lamp, const char* boom) {
        Bar b; b.g = g; b.name = name; b.hinge = hinge;
        const glm::vec2 r(-g.dir.y, g.dir.x), bp = g.at + r * 0.3f;
        b.bar = glm::vec3(bp.x, eng.sys<CarGroundSys>().people_ground(bp.x, bp.y), bp.y);
        b.yaw = std::atan2(g.dir.x, -g.dir.y);
        b.part=eng.gate_parts_.size();
        const std::string_view path=boom;
        if (path.ends_with("boom_long.mesh")) b.length=5.8f;
        if (path.ends_with("boom_mid.mesh")) b.length=5.4f;
        if (path.ends_with("boom_staff.mesh")) b.length=4.f;
        G.bars.push_back(b);
        srv_world().gates.push_back({ g, name, b.bar, b.yaw, false });      // (the same list, for the server module: boom k is boom k)
        eng.gate_parts_.push_back(placed(load(boom), hinge, 8.0f));
        const glm::mat4 L = glm::translate(glm::mat4(1.0f), lamp);
        eng.gate_parts_.push_back(placed(load("assets/signal/gate_lamp_r.mesh"), L, 2.0f));
        eng.gate_parts_.push_back(placed(load("assets/signal/gate_lamp_g.mesh"), L, 2.0f));
        log::infof("[gates] %s: a boom at (%.0f, %.0f), the lane driven (%.2f, %.2f), checked %.1f s", name, g.at.x, g.at.y, g.dir.x, g.dir.y, g.check_s);
        return int(G.bars.size()) - 1;
    };
    // a gate of make_gate.py (o: its origin, e: back along the road, away from the place): a boom each way, 3.9 m out
    auto pair = [&](const char* in_name, const char* out_name, glm::vec3 o, glm::vec2 e, float check, bool tailgate) {
        const glm::vec3 ex(e.x, 0.0f, e.y), ny(e.y, 0.0f, -e.x);
        const glm::mat4 M(glm::vec4(ex, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-ny, 0.0f), glm::vec4(o, 1.0f));
        for (float s : { 1.0f, -1.0f }) {                      // (the lane in lies on the model's +Y side)
            npc::GateBarrier g;
            g.at = glm::vec2(o.x, o.z) + e * 3.9f + glm::vec2(ny.x, ny.z) * (s * 1.6f);
            g.dir = s > 0.0f ? -e : e;
            g.half_w = 1.6f; g.check_s = check; g.tailgate = tailgate;
            glm::mat4 H = M * glm::translate(glm::mat4(1.0f), glm::vec3(3.9f, 0.95f, -s * 3.55f));
            if (s < 0.0f) H = H * glm::rotate(glm::mat4(1.0f), kPi, glm::vec3(0.0f, 1.0f, 0.0f));
            add(s > 0.0f ? in_name : out_name, g, H, glm::vec3(M * glm::vec4(3.9f, 1.14f, -s * 3.85f, 1.0f)), "assets/signal/boom.mesh");
        }
    };
    if (!G.tower) {
        // THE HOTEL'S PLAZA (2026-12-27, the owner: "a larger entry and exit gate area with more gates, 4 a direction; entry to the
        // right, exit to the left"): four lanes in, north of its axis, four out - engine/hotel_junction.h; the islands, booths and
        // the roof are the package tower_gate (tools/tower/make_gate_plaza.py). Ticket booms: quick, and up for the next car.
        G.tower = true;
        if (places::home().find("tower_gate")) {
            using namespace hotel_junction;
            const glm::vec3 o = places::home().origin("tower", glm::vec3(kTowerX, kTowerH, kTowerZ));
            static const char* in_name[kGates] = { "the hotel, in 1", "the hotel, in 2", "the hotel, in 3", "the hotel, in 4" };
            static const char* out_name[kGates] = { "the hotel, out 1", "the hotel, out 2", "the hotel, out 3", "the hotel, out 4" };
            for (float s : { 1.0f, -1.0f }) for (int g = 0; g < kGates; ++g) {
                npc::GateBarrier b;
                const float X = s > 0.0f ? kGateIn : kGateOut, Y = s * lane_y(g);
                b.at = glm::vec2(o.x + X, o.z - Y);
                b.dir = glm::vec2(-s, 0.0f);
                b.half_w = kLanePitch * 0.5f; b.check_s = s > 0.0f ? 0.8f : npc::kGateOutCheckS; b.tailgate = true;
                // (the hinge on the island at the driver's left, where the booth stands: the boom lies across the lane from there)
                const float hy = Y - s * (kLaneHalf + kHinge), gy = eng.sys<CarGroundSys>().people_ground(o.x + X, o.z - hy);
                glm::mat4 H = glm::translate(glm::mat4(1.0f), glm::vec3(o.x + X, gy + 0.95f, o.z - hy));
                if (s > 0.0f) H = H * glm::rotate(glm::mat4(1.0f), kPi, glm::vec3(0.0f, 1.0f, 0.0f));
                add(s > 0.0f ? in_name[g] : out_name[g], b, H, glm::vec3(o.x + X, gy + 1.14f, o.z - hy + s * 0.3f), "assets/signal/boom.mesh");
            }
        }
    }
    if (!G.site && eng.launch_gate_ != glm::vec3(0.0f)) {
        G.site = true;
        pair("the launch site, in", "the launch site, out", eng.launch_gate_, glm::vec2(1.0f, 0.0f), 3.0f, false);
    }
    if (!G.power) {
        // THE POWER STATION (tools/power/make_station.py gate_complex: the lock between its two fences; engine/
        // power_station.h): a boom each way on the inner fence's line, under the canopy by the gatehouse. Its
        // guards look every vehicle over - five seconds - and nobody follows another through.
        G.power = true;
        if (highway::power_road_line() >= 0 && !std::getenv("VIBE_NO_POWER")) {
            const glm::vec3 base = places_origin_power();
            const float gx = power_station::kRoadX, gz = power_station::kGateZ - 3.9f;
            pair("the power station, in", "the power station, out", glm::vec3(gx, base.y + power_station::kSlabTop + 0.03f, gz), glm::vec2(0.0f, 1.0f), 5.0f, false);
        }
    }
    if (!G.circuit) {
        G.circuit = true;
        if (places::home().find("northbank")) {
            const auto o = places::home().origin("northbank");
            const auto gate = [&](float x, const char* in, const char* out) {
                // pair() places both hinges 3.9 m towards the public road.
                const size_t first = G.bars.size();
                pair(in, out, {o.x + x, o.y + northbank::parkingY, o.z + northbank::gateZ - 3.9f},
                     {0.f, 1.f}, 1.2f, false);
                for (size_t i = first; i < G.bars.size(); ++i) G.bars[i].paddock = true;
            };
            gate(northbank::westGateX, "Northbank west in", "Northbank west out");
            gate(northbank::eastGateX, "Northbank east in", "Northbank east out");
        }
    }
    if (!G.field) {
        bool mouth = false;
        for (const highway::Junction& J : highway::junctions()) mouth = mouth || (J.on && J.kind == highway::Junction::kMouth && J.tag == highway::Junction::kTagAirfield);
        if (!mouth) return;
        G.field = true;
        // THE AIRBASE (tools/airfield/make_airfield.py gate(): the island between the lanes at x 1440 .. 1452, a
        // post for each lane's boom on it at x 1447 (in, the north lane) and 1448 (out); the road z -436 .. -424).
        // THE SCANNER stands before the fence: its middle at x 1455.5, the first boom at x 1463.
        const float y = eng.sys<CarGroundSys>().people_ground(1455.5f, -432.5f);
        const glm::mat4 I(1.0f);
        npc::GateBarrier a, b, o;
        a.at = glm::vec2(1463.0f, -432.5f); a.dir = glm::vec2(-1.0f, 0.0f); a.half_w = 2.9f; a.check_s = 1.2f; a.need_clear = true; a.beyond = 15.5f;
        b.at = glm::vec2(1447.0f, -432.5f); b.dir = glm::vec2(-1.0f, 0.0f); b.half_w = 2.9f; b.check_s = 5.0f;
        o.at = glm::vec2(1448.0f, -427.5f); o.dir = glm::vec2(1.0f, 0.0f);  o.half_w = 2.9f; o.check_s = npc::kGateOutCheckS; o.tailgate = true;      // (the way out: npc/gate.h kGateOutCheckS)
        const int ia = add("the airbase's scanner, first boom", a, glm::translate(I, glm::vec3(1463.0f, y + 0.95f, -436.3f)), glm::vec3(1463.0f, y + 1.14f, -436.6f), "assets/signal/boom_long.mesh");
        const int ib = add("the airbase's scanner, second boom", b, glm::rotate(glm::translate(I, glm::vec3(1447.0f, y + 1.05f, -430.0f)), kPi, glm::vec3(0.0f, 1.0f, 0.0f)), glm::vec3(1447.0f, y + 1.2f, -430.0f), "assets/signal/boom_mid.mesh");
        add("the airbase, out", o, glm::translate(I, glm::vec3(1448.0f, y + 1.05f, -430.0f)), glm::vec3(1448.0f, y + 1.2f, -430.0f), "assets/signal/boom_mid.mesh");
        G.bars[size_t(ia)].g.after = ib; G.bars[size_t(ib)].g.after = ia;
        srv_world().gates[size_t(ia)].g.after = ib; srv_world().gates[size_t(ib)].g.after = ia;
        Scan sc; sc.first = ia; sc.second = ib;
        const glm::vec3 so(1455.5f, y, -430.0f);
        sc.at = glm::translate(I, so);
        for (CastleMeshGpu& g : placed(load("assets/signal/scanner.mesh"), sc.at, 16.0f)) eng.sig_dress_.push_back(g);
        sc.parts = eng.gate_parts_.size();
        eng.gate_parts_.push_back(placed(load("assets/signal/scan_ring.mesh"), sc.at, 16.0f));
        eng.gate_parts_.push_back(placed(load("assets/signal/scan_red.mesh"), sc.at, 16.0f));
        eng.gate_parts_.push_back(placed(load("assets/signal/scan_green.mesh"), sc.at, 16.0f));
        G.scans.push_back(sc);
        // (solid: the arch's legs, the masts, the first boom's housing - the model's +Y is north: z = -430 - Y)
        auto solid = [&](float x0, float y0, float x1, float y1, float h) {
            eng.world_.aabbs.push_back({ glm::vec3(so.x + x0, y - 0.4f, so.z - y1), glm::vec3(so.x + x1, y + h, so.z - y0) });
        };
        for (float s : { 1.0f, -1.0f }) solid(-0.5f, std::min(s * 6.5f, s * 7.3f), 0.5f, std::max(s * 6.5f, s * 7.3f), 5.6f);
        for (float x : { -5.6f, -2.8f, 2.8f, 5.6f }) solid(x - 0.14f, 6.25f, x + 0.14f, 6.55f, 3.5f);
        for (float x : { -4.2f, 0.0f, 4.2f }) solid(x - 0.12f, -0.15f, x + 0.12f, 0.15f, 1.1f);
        solid(7.28f, 6.38f, 7.72f, 6.82f, 1.1f);
        // THE STAFF LANE (2026-12-07, the third round of "the entrance to the airfield is causing major traffic jams":
        // the scanner lets one car in every 14 - 20 s and its queue ran back into the coast road's junction). A second
        // lane in, north of the road (make_airfield.py staff_lane, engine/airfield.h kStaffLane*): its own booth on the
        // island and its own boom, a badge check of a few seconds - the commuters who live at the airfield take it
        // (npc_world.cpp); the scanner stays for everybody else. No lock: one boom, nobody follows another through.
        if (!airfield_staff_lane_off()) {
            const float sy = eng.sys<CarGroundSys>().people_ground(airfield::kStaffBoomX, airfield::kStaffLaneZ);
            npc::GateBarrier s;
            s.at = glm::vec2(airfield::kStaffBoomX, airfield::kStaffLaneZ); s.dir = glm::vec2(-1.0f, 0.0f);
            s.half_w = airfield::kStaffLaneHalfW; s.check_s = airfield::kStaffCheckS;
            add("the airbase's staff lane", s, glm::rotate(glm::translate(I, glm::vec3(airfield::kStaffBoomX, sy + 0.95f, airfield::kStaffHingeZ)), kPi, glm::vec3(0.0f, 1.0f, 0.0f)),
                glm::vec3(airfield::kStaffBoomX, sy + 1.14f, airfield::kStaffHingeZ + 0.3f), "assets/signal/boom_staff.mesh");
        }
    }
}

// A closed arm spans its own lane. Stop the nose before the detection
// line so the driver gets a full check. The other lane can stay closed.
void northbank::gate_boxes(glm::vec3 at, float reach, std::vector<PhysOrientedBox>& out) {
    for (const Bar& b : GS().bars) {
        if (!b.stops_car() || std::abs(b.bar.x-at.x) > reach || std::abs(b.bar.z-at.z) > reach) continue;
        // gate_look treats the interval from 0.4 m before to 0.8 m after
        // the arm as occupied. Stop short on either approach, including a
        // car trying the exit backwards, without triggering its safety lift.
        // The two painted stop lines are 1.7 m from the hinge.
        out.push_back({b.bar + glm::vec3(0.f,.85f,0.f), {1.65f,.43f,1.7f}, 0.f});
    }
}

// (signals_space) every barrier's step, its boom, its bar
void DoorsSys::gates_space(npc::VehicleSpace& V, float dt) {
    gates_setup();
    Gates& G = GS();
    static const bool lg = std::getenv("VIBE_LOG_GATES") != nullptr;
    // (2026-12-03) THE SERVER MODULE decides the booms (server::Server::step_gates: what each one sees, the
    // locks, its bar on the lane); here they are shown. dt < 0: a client's call - nothing is stepped, the
    // booms are as the host told (server::show).
    (void)V;
    server::World& W = srv_world();
    if (dt >= 0.0f) srv().step_gates(dt);
    {
        std::istringstream ls(srv().take_log());
        for (std::string line; std::getline(ls, line);) if (lg) log::infof("%s", line.c_str());
    }
    for (size_t k = 0; k < G.bars.size(); ++k) {
        Bar& b = G.bars[k];
        const bool stopped = b.stops_car();
        const float was_up=b.g.up;
        if (k < W.gates.size()) { b.g = W.gates[k].g; b.barred = W.gates[k].barred; }
        // A fast approach needs to reach the arm before its stop box can
        // stop the car. Only remove that box here. The server still tests
        // the actual crossing, so braking short leaves the arm intact.
        if (b.paddock) {
            bool clear=false;
            if (eng.jeep_ && eng.jeep_->spawned && eng.jeep_->posed) {
                const auto& J=*eng.jeep_;
                float hw,z0,z1; J.body_box(hw,z0,z1);
                const glm::vec3 p(J.st.body*glm::vec4(0,0,.5f*(z0+z1),1));
                const float along=glm::dot(glm::vec2(p.x,p.z)-b.g.at,b.g.dir);
                const auto velocity=J.st.velocity;
                const float speed=glm::dot(glm::vec2(velocity.x,velocity.z),b.g.dir);
                const float side=std::abs(p.x-b.bar.x);
                const float gap=std::abs(along)-.5f*(z1-z0);
                if (side<b.g.half_w+hw+1.f)
                    clear=(gap<2.1f && b.clear) ||
                          (gap<3.f+prop_break::clear_reach(std::abs(speed)) && along*speed<0 &&
                           std::abs(speed)>=npc::kGateBreakSpeed);
            }
            b.clear=clear;
        }
        // The vehicle caches nearby boxes across frames. Refresh only at
        // the clearance threshold, including when a remote host opens it.
        if (b.stops_car() != stopped || (b.last < 0 && b.paddock))
            for (JeepState* car : eng.jeep_all_) if (car) car->obst_sig = ~size_t(0);
        const bool broken=b.g.st==npc::GateBarrier::Broken;
        const bool just_broke=broken && b.last!=npc::GateBarrier::Broken;
        b.last=int(b.g.st);
        const float lift=broken ? was_up:b.g.up;
        const float u=lift*lift*(3.f-2.f*lift);
        glm::mat4 M=glm::rotate(b.hinge,-glm::radians(84.f)*u,glm::vec3(1,0,0));
        if (just_broke) {
            const auto travel=glm::vec3(b.g.dir.x,0,b.g.dir.y)*(b.g.strike<0.f ? -1.f:1.f);
            const auto span=glm::vec3(b.hinge[2]);
            const auto hinge=glm::vec3(b.hinge[3]);
            const float speed=std::abs(b.g.strike);
            const auto kind=prop_break::Kind::Boom;
            // A late join sees the fallen arm without replaying the impact.
            b.loose=b.hinge;
            b.loose[3]=glm::vec4(hinge+travel*2.f,1.f);
            b.loose[3].y=b.bar.y+.1f;
            if (eng.physics_ && b.g.t<.75f) {
                const float mass=eng.jeep_ ? std::max(300.f,eng.jeep_->tune.mass):1500.f;
                const auto hit=prop_break::car_strike(kind,mass,speed);
                const float throw_speed=std::min(16.f,.68f*hit.piece_v);
                const glm::vec3 vel=travel*throw_speed+glm::vec3(0,1.4f+.13f*throw_speed,0);
                const auto spin=glm::cross(span,travel)*std::min(8.f,throw_speed*1.6f/b.length)+travel*2.7f;
                const PhysicsWorld::StaticBox boxes[]={
                    {{0,0,b.length*.5f},{.05f,.055f,b.length*.5f}},
                    {{0,0,-.2f},{.085f,.09f,.2f}}};
                b.body=eng.physics_->add_debris_compound(boxes,2,hinge+travel*.24f,glm::quat_cast(glm::mat3(M)),
                    prop_break::spec(kind).mass,vel,spin);
                if (b.body && (std::abs(hinge.x)>1000 || std::abs(hinge.z)>1000)) {
                    // The gate can be outside the persistent physics tile.
                    constexpr int n=16;
                    constexpr float cell=2.f;
                    const auto mid=hinge+span*(.5f*b.length)+vel*.55f;
                    const auto org=glm::vec2(mid.x,mid.z)-glm::vec2(.5f*cell*(n-1));
                    float h[n*n];
                    for (int z=0;z<n;++z) for (int x=0;x<n;++x)
                        h[z*n+x]=eng.sample_terrain_height(org.x+x*cell,org.y+z*cell);
                    b.ground=eng.physics_->add_ground_patch(h,n,org,cell);
                }
                if (b.body) b.loose=M;
                if (eng.jeep_ && eng.jeep_->spawned && eng.jeep_->posed) {
                    const auto centre=glm::vec3(eng.jeep_->st.body[3]);
                    const auto point=hinge+span*std::clamp(glm::dot(centre-hinge,span),.1f,b.length);
                    const float approach=glm::dot(eng.jeep_->st.velocity,travel);
                    if (glm::distance(centre,point)<8.f && approach>npc::kGateBreakSpeed*.6f &&
                        (dt<0.f || (npc::vs_index(b.g.striker)<eng.jeep_all_.size() && eng.jeep_all_[npc::vs_index(b.g.striker)]==eng.jeep_))) {
                        eng.physics_->vehicle_impulse(-travel*(mass*(speed-hit.car_v)),point);
                        if (eng.cdmg_) {
                            eng.cdmg_->struck_t=.2f;
                            if (eng.cdmg_->bangs.size()<32) eng.cdmg_->bangs.push_back({point,std::min(8.f,2.f+.14f*speed),0.f});
                            if (hit.dent_speed>1.5f) eng.cdmg_->hit(*eng.jeep_,point,travel,hit.dent_speed,0.f,"gate arm");
                        }
                    }
                }
                if (gpup::on()) {
                    gpup::Burst bits; bits.kind=gpup::Debris; bits.count=20; bits.pos=hinge;
                    bits.vel=vel*.45f; bits.cone=1.2f; bits.speed_jit=.7f; bits.size=.024f;
                    bits.size_jit=.65f; bits.life=1.5f; bits.color={.72f,.66f,.55f}; bits.floor_y=b.bar.y;
                    gpup::emit(bits);
                }
                if (lg) log::infof("[gates] %s arm freed at %.1f m/s, debris %u",b.name,double(speed),b.body);
            }
        }
        if (b.body && eng.physics_) {
            glm::mat4 pose(1.f);
            if (eng.physics_->get_body_world_matrix(b.body,pose)) b.loose=pose;
            if (!broken || b.g.t>10.f || (b.g.t>.5f && !eng.physics_->is_body_active(b.body))) {
                eng.physics_->remove_body(b.body); b.body=0;
                if (b.ground) { eng.physics_->remove_body(b.ground); b.ground=0; }
            }
        }
        if (broken) M=b.loose;
        if (b.part<eng.gate_parts_.size()) for (auto& p:eng.gate_parts_[b.part]) {
            p.xf_prev=p.xf; p.xf=M;
            const auto centre=glm::vec3(M[3])+glm::vec3(M[2])*(b.length*.5f);
            p.bmin=centre-glm::vec3(.5f*b.length+.6f);
            p.bmax=centre+glm::vec3(.5f*b.length+.6f);
        }
    }
    // the scanner's plane of light: along the car and back, twice, while the second boom checks it
    for (const Scan& sc : G.scans) {
        const npc::GateBarrier& g = G.bars[size_t(sc.second)].g;
        const float ph = g.st == npc::GateBarrier::Check ? glm::clamp(g.t / std::max(g.check_s, 0.1f), 0.0f, 1.0f) : 0.0f;
        const float x = glm::mix(6.6f, -7.0f, 0.5f - 0.5f * std::cos(ph * 4.0f * kPi));
        const glm::mat4 M = sc.at * glm::translate(glm::mat4(1.0f), glm::vec3(x, 0.0f, 0.0f));
        if (sc.parts < eng.gate_parts_.size()) for (CastleMeshGpu& p : eng.gate_parts_[sc.parts]) { p.xf_prev = p.xf; p.xf = M; }
    }
}

// (signals_obstacles) the booms that are down, as things that stand on the road
void DoorsSys::gates_obstacles(std::vector<npc::Obstacle>& obs) const {
    const Gates& G = GS();
    for (size_t k = 0; k < G.bars.size(); ++k) {
        const Bar& b = G.bars[k];
        if (!b.barred) continue;
        npc::Obstacle o;
        o.id = 63000u + uint32_t(k); o.pos = b.bar; o.yaw = b.yaw; o.half_w = 0.6f; o.half_l = 0.3f;
        obs.push_back(o);
    }
}

void DoorsSys::gates_parts(std::vector<const CastleMeshGpu*>& out) const {
    const Gates& G = GS();
    const glm::vec3 eye = eng.player_.eye_position();
    for (const Bar& b:G.bars) {
        if (b.part+2>=eng.gate_parts_.size()) continue;
        if (glm::distance(b.bar, eye) > 700.0f) continue;
        for (const auto& g:eng.gate_parts_[b.part]) out.push_back(&g);
        if (b.g.st!=npc::GateBarrier::Broken)
            for (const auto& g:eng.gate_parts_[b.part+(b.g.green() ? 2:1)]) out.push_back(&g);
    }
    for (const Scan& sc : G.scans) {
        if (sc.parts + 2 >= eng.gate_parts_.size() || glm::distance(glm::vec3(sc.at[3]), eye) > 900.0f) continue;
        const npc::GateBarrier& g = G.bars[size_t(sc.second)].g;
        if (g.st==npc::GateBarrier::Broken) continue;
        if (g.st == npc::GateBarrier::Check) for (const CastleMeshGpu& p : eng.gate_parts_[sc.parts]) out.push_back(&p);
        for (const CastleMeshGpu& p : eng.gate_parts_[sc.parts + (g.green() ? 2 : 1)]) out.push_back(&p);
    }
}


// (net_audit.cpp, VIBE_LOG_NET) each boom: its state (0 down, 1 checking, 2 rising, 3 up, 4 falling, 5 broken) and how far up
std::string gates_audit() {
    const Gates& G = GS();
    std::string o = std::to_string(G.bars.size()) + ":";
    for (const Bar& b : G.bars) { char t[32]; std::snprintf(t, sizeof(t), " %d/%.2f", int(b.g.st), double(b.g.up)); o += t; }
    return o;
}

}  // namespace vibe
