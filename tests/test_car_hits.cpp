// HOW A DRIVEN CAR BEHAVES IN AND AFTER A HIT (2026-12-04; the cage-driven car, src/engine/cage_car.h):
// where its mass is against its real measures, a wall at 60 km/h (head-on, glancing, side-on), a kerb
// met sideways, a roll once begun. "[car_hits]": the numbers are printed, what must hold is checked.
// The cars are the game's own where their models are there (assets/<kind>/body.mesh + its json: the
// cage is built from the body as the game builds it); else a box of a saloon's size.
#include "engine/cage_car.h"
#include "engine/road_rock.h"
#include "engine/volcano.h"
#include "engine/vehicle_ground_patch.h"
#include "../shaders/pavement.glsl"
#include "engine/northbank_cars.h"
#include "engine/northbank.h"
#include "engine/ramp_wall.h"
#include "engine/car_crash.h"
#include "engine/net/crash_sync.h"
#include "engine/car_engine.h"
#include "engine/car_inner_parts.h"
#include "engine/car_response.h"
#include "engine/car_impact.h"
#include "engine/net/net_state.h"
#include "engine/rolling_tyre.h"
#include "engine/car_tyre_contact.h"
#include "engine/car_panel_motion.h"
#include "engine/car_sheet.h"
#include "engine/car_panel_field.h"
#include "engine/car_measure.h"
#include "engine/car_wheelhouse.h"
#include "engine/car_edge_sweep.h"
#include "engine/car_contact_rays.h"
#include "engine/race_field.h"
#include "crash_compare.h"
#include <filesystem>
#include <chrono>
#include "engine/car_flap.h"
#include "engine/car_crashfx.h"
#include "engine/car_damage.h"
#include "engine/panel_mesh.h"
#include "engine/prop_break.h"
#include "npc/car_handling.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;

namespace {
constexpr float kDt = 1.0f / 120.0f;

// The ground: flat at 0, and from x = step_x on `step_h` higher - at once (a kerb: step_w 0) or over
// step_w metres (a bank). A wall: solid where dot(x - wall_p, wall_n) < 0.
struct Scene : cage_car::World {
    float step_x = 1e9f, step_h = 0.0f, step_w = 0.0f;
    bool  wall = false;
    glm::vec3 wall_p{0.0f}, wall_n{0.0f, 0.0f, 1.0f};
    float friction = 0.5f;                       // (the world's, as PhysicsWorld gives it)
    uint32_t wall_other = 0; float wall_friction = -1.0f;      // (the wall as another car: its key + 1 and the friction PhysicsWorld gives a car, physics_world.cpp CageWorld::collide)
    float height(float x) const {
        if (x < step_x) return 0.0f;
        return step_w > 1e-4f ? step_h * std::min((x - step_x) / step_w, 1.0f) : step_h;
    }
    glm::vec3 normal(float x) const {
        if (step_w > 1e-4f && x > step_x && x < step_x + step_w) return glm::normalize(glm::vec3(-step_h / step_w, 1.0f, 0.0f));
        return glm::vec3(0.0f, 1.0f, 0.0f);
    }
    void collide(const cage_car::Car& car, std::vector<cage_car::Contact>& out) override {
        for (const glm::vec3& x : car.contact_points_world()) {
            const float h = height(x.x);
            if (x.y < h + 0.03f) {
                cage_car::Contact c; c.p = x; c.friction = friction;
                const float up = h - x.y, in = x.x - step_x;
                if (step_w <= 1e-4f && step_h > 0.0f && in >= 0.0f && in < up) { c.n = glm::vec3(-1.0f, 0.0f, 0.0f); c.q = glm::vec3(step_x, x.y, x.z); }      // (the kerb's face)
                else { c.n = normal(x.x); c.q = glm::vec3(x.x, h, x.z); }
                out.push_back(c);
            }
            if (wall) {
                const float d = glm::dot(x - wall_p, wall_n);
                if (d < 0.03f) { cage_car::Contact c; c.p = x; c.q = x - wall_n * d; c.n = wall_n; c.friction = wall_friction >= 0.0f ? wall_friction : friction; c.other = wall_other; c.ground = false; out.push_back(c); }
            }
        }
    }
    bool ray(glm::vec3 from, glm::vec3 dir, float len, float& t, glm::vec3& n) override {
        if (dir.y >= -1e-4f) return false;
        float tt = from.y / -dir.y;
        for (int i = 0; i < 8; ++i) tt = (from.y - height(from.x + dir.x * tt)) / -dir.y;
        if (tt < 0.0f || tt > len) return false;
        t = tt; n = normal(from.x + dir.x * tt);
        return true;
    }
};

// ---- the game's cars
struct Kind { const char* dir; const char* json; float mass; };
constexpr Kind kKinds[] = {
    { "sportscar", "car.json", 1480.0f }, { "saloon", "car.json", 1750.0f }, { "muscle", "car.json", 1620.0f }, { "hatchback", "car.json", 1250.0f },
    { "roadster", "car.json", 1050.0f }, { "jeep", "jeep.json", 1250.0f }, { "pickup", "car.json", 2150.0f }, { "suv", "car.json", 2200.0f },
    { "van", "car.json", 2400.0f }, { "truck", "car.json", 5200.0f }, { "bus", "car.json", 12500.0f }, { "banger", "car.json", 1380.0f },
};
float json_num(const std::string& s, const char* key, float dflt) {
    const size_t i = s.find(std::string("\"") + key + "\"");
    if (i == std::string::npos) return dflt;
    const size_t c = s.find(':', i);
    return c == std::string::npos ? dflt : float(std::atof(s.c_str() + c + 1));
}
glm::vec3 json_vec3(const std::string& s,const char* key,glm::vec3 dflt);
struct Built {
    cage_car::Params p;
    car_damage::Cage cage;
    glm::vec3 lo{0.0f}, hi{0.0f};
    float track = 1.6f, wheelbase = 2.8f;
    bool real = false;
};
Built build(const char* dir, int tyre_model = 0, const Kind* model = nullptr, std::vector<glm::vec3>* body = nullptr) {
    Built B;
    std::vector<glm::vec3> pts;
    const Kind* K = model;
    for (const Kind& k : kKinds) if (std::string(k.dir) == dir) K = &k;
    std::string js;
    if (K) {
        std::ifstream m(std::string("assets/") + dir + "/body.mesh");
        std::string line;
        while (std::getline(m, line)) {
            if (line.empty() || line[0] == 'm') continue;
            glm::vec3 v; if (std::sscanf(line.c_str(), "%f %f %f", &v.x, &v.y, &v.z) == 3) pts.push_back(v);
        }
        std::ifstream j(std::string("assets/") + dir + "/" + K->json);
        std::stringstream ss; ss << j.rdbuf(); js = ss.str();
    }
    B.real = pts.size() > 100 && !js.empty();
    if (body) *body = pts;
    auto& d = B.p.d;
    float R = 0.34f;
    if (B.real) {
        B.track = json_num(js, "track", 1.6f); B.wheelbase = json_num(js, "wheelbase", 2.8f); R = json_num(js, "wheel_radius", 0.34f);
        d.mass = K->mass;
    } else {
        for (int i = 0; i <= 10; ++i) for (int j = 0; j <= 6; ++j) for (int k = 0; k <= 22; ++k)
            if (i == 0 || i == 10 || j == 0 || j == 6 || k == 0 || k == 22) pts.push_back({ -0.9f + 0.18f * float(i), 0.2f + 0.2f * float(j), -2.3f + 0.2091f * float(k) });
        B.track = 1.6f; B.wheelbase = 2.9f; d.mass = 1750.0f;
    }
    B.lo = B.hi = pts[0];
    for (const glm::vec3& v : pts) { B.lo = glm::min(B.lo, v); B.hi = glm::max(B.hi, v); }
    const float ht = 0.5f * B.track, hw = 0.5f * B.wheelbase;
    d.wheel_pos[0] = { -ht, R, -hw }; d.wheel_pos[1] = { ht, R, -hw }; d.wheel_pos[2] = { -ht, R, hw }; d.wheel_pos[3] = { ht, R, hw };
    d.wheel_radius = R;
    northbank::tyre_shoulders(dir,pts,d.wheel_pos,R);
    B.cage = car_damage::build_cage(pts.data(), pts.size(), B.lo, B.hi);
    B.p.nodes = B.cage.rest;
    B.p.d.structure=car_structure::layout(dir);
    B.p.d.rear_engine=B.p.d.structure.aft;
    for (const auto& b : B.cage.beams) B.p.beams.push_back({ b.a, b.b });
    const npc::CarHandling* hd = npc::car_handling(B.real ? dir : "saloon");
    REQUIRE(hd != nullptr);
    B.p.chassis_k = hd->chassis_k; B.p.chassis_damp = hd->chassis_damp;
    d.chassis_k = hd->chassis_k; d.chassis_damp = hd->chassis_damp;
    d.gravity = 14.2f; d.bump_stop = 1.0f; d.load_sensitivity = 0.10f; d.grip = 1.06f;
    d.suspension_hz = hd->spring_hz; d.suspension_damping = hd->damping;
    d.suspension_travel_up = hd->travel_up * R; d.suspension_travel_down = hd->travel_down * R; d.long_travel = hd->long_travel;
    d.suspension_rest = std::max(0.30f, d.suspension_travel_up + 0.06f);
    d.antiroll = hd->antiroll; d.com_height = hd->com_height; d.front_weight = hd->front_weight;
    d.slide_drop = hd->slide_drop; d.damping_speed = hd->damping_speed; d.tyre_node_speed = hd->tyre_node_speed; d.locked_diff = hd->locked_diff;
    d.engine_torque = 0.22f * d.mass; d.brake_torque = 2.0f * d.mass; d.handbrake_torque = 3.5f * d.mass;
    d.tyre_model = tyre_model;
    if (const char* e = std::getenv("HIT_K")) { B.p.chassis_k = d.chassis_k = float(std::atof(e)); }
    if (const char* e = std::getenv("HIT_CG")) B.p.crush_g = float(std::atof(e));
    if (const char* e = std::getenv("HIT_CP")) B.p.crush_paths = float(std::atof(e));
    if (const char* e = std::getenv("HIT_CMIN")) B.p.crush_min = float(std::atof(e));
    if (const char* e = std::getenv("HIT_DAMP")) { B.p.chassis_damp = d.chassis_damp = float(std::atof(e)); }
    if (const char* e = std::getenv("HIT_G")) d.gravity = float(std::atof(e));      // (the fall the car is given: 14.2 in the game)
    return B;
}

// Straighten the first Northbank bend while preserving its bevel,
// corrugation, run-in and run-out under each wheel and body point.
struct NorthbankStrip final : cage_car::World {
    float width=0.f;
    float height(glm::vec3 p) const {
        if (width>0.f) return pavement::roadRelief({680.f-p.z,-3600.f+p.x},std::abs(p.x)/width,width);
        return northbank::kerb(378.f-p.z,p.x);
    }
    glm::vec3 normal(glm::vec3 p) const {
        const glm::vec3 x(.02f,0,0),z(0,0,.02f);
        return glm::normalize(glm::vec3(height(p-x)-height(p+x),.04f,height(p-z)-height(p+z)));
    }
    bool ray(glm::vec3 from,glm::vec3 dir,float len,float& t,glm::vec3& n) override {
        if (dir.y>=-.01f) return false;
        t=0;
        for (int i=0;i<4;++i) t=(height(from+dir*t)-from.y)/dir.y;
        if (t<0 || t>len) return false;
        n=normal(from+dir*t);
        return true;
    }
    void collide(const cage_car::Car& car,std::vector<cage_car::Contact>& out) override {
        for (auto p:car.contact_points_world()) {
            const auto h=height(p);
            if (p.y>h+.03f) continue;
            cage_car::Contact hit;
            hit.p=p; hit.q={p.x,h,p.z}; hit.n=normal(p); hit.depth=h-p.y;
            out.push_back(hit);
        }
    }
};

struct Run {
    cage_car::Car car;
    Scene world;
    Built B;
    float t = 0.0f;
    void init(const char* dir, int tyre_model = 0, glm::mat4 pose = glm::mat4(1.0f)) { B = build(dir, tyre_model); car.init(B.p, pose); settle(1.0f); t = 0.0f; }
    void settle(float s) { for (float x = 0.0f; x < s; x += kDt) car.step(kDt, world); }
    void step() { car.step(kDt, world); t += kDt; }
    float M() const { return B.p.d.mass; }
    glm::vec3 up() const { return car.rotation()[1]; }
    glm::vec3 fwd() const { return -car.rotation()[2]; }
    float speed() const { return glm::length(car.velocity()); }
    float tilt_deg() const { return glm::degrees(std::acos(std::clamp(up().y, -1.0f, 1.0f))); }
    // what moves: along and turning (J), of the car as one rigid thing
    float kinetic() const { const glm::vec3 w = car.angular_velocity(); return 0.5f * M() * glm::dot(car.velocity(), car.velocity()) + 0.5f * glm::dot(w, car.inertia() * w); }
    void throw_at(glm::vec3 v) { car.impulse(v * M(), car.com()); }
    // the furthest a point of the cage is from where it was built (m, the car's frame): the dent
    float dent() const {
        const glm::mat4 P = car.pose();
        const glm::mat3 Rt = glm::transpose(glm::mat3(P));
        const std::vector<glm::vec3> w = car.nodes_world();
        float m = 0.0f;
        for (size_t i = 0; i < w.size(); ++i) m = std::max(m, glm::distance(Rt * (w[i] - glm::vec3(P[3])), B.p.nodes[i]));
        return m;
    }
    bool at_rest() const { return speed() < 0.3f && glm::length(car.angular_velocity()) < 0.2f; }
};

// ---- a wall at `kmh`: `way` 0 head-on, 1 glancing (the car's path 30 degrees off the wall's face), 2 side-on
struct WallHit { float e = 0.0f, kept = 0.0f, spin = 0.0f, tilt = 0.0f, rest_s = 0.0f, energy_left = 0.0f, dent = 0.0f, along = 0.0f, crush = 0.0f, peak_g = 0.0f; bool finite = true; };
WallHit wall_hit(const char* dir, int way, float kmh, int tyre_model = 0, std::vector<glm::vec3>* shape = nullptr, std::vector<float>* over = nullptr, std::vector<glm::vec3>* over_pts = nullptr, float car_friction = -1.0f, std::vector<float>* over_beams = nullptr) {
    WallHit r;
    Run S; S.init(dir, tyre_model);
    if (car_friction >= 0.0f) { S.world.wall_other = 1; S.world.wall_friction = car_friction; }      // (the wall is a car's side that does not move)
    const float v = kmh / 3.6f;
    // the car faces -z; the wall stands 6 m off in the way it is thrown
    glm::vec3 go(0.0f, 0.0f, -1.0f);
    if (way == 1) go = glm::normalize(glm::vec3(0.0f, 0.0f, -1.0f));
    if (way == 2) go = glm::vec3(1.0f, 0.0f, 0.0f);
    glm::vec3 n = -go;                                           // (the wall's face looks back at the car)
    if (way == 1) { const float a = glm::radians(60.0f); n = glm::vec3(std::sin(a), 0.0f, std::cos(a)); }      // (its face 30 degrees off the car's path)
    S.world.wall_n = n;
    const float reach = way == 2 ? 0.5f * (S.B.hi.x - S.B.lo.x) : -S.B.lo.z;
    if (way == 2) { S.throw_at(go * v); S.step(); }
    else {      // (driven up to speed, so its wheels turn as they should; then no pedal)
        S.car.input(1.0f, 0.0f, 0.0f, 0.0f, 1.0f);
        for (int i = 0; i < 4000 && glm::dot(S.car.velocity(), go) < v; ++i) S.step();
        S.car.input(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    {   // (the wall put where it will be met 3 m on)
        const glm::vec3 c = S.car.com();
        S.world.wall = true;
        S.world.wall_p = glm::vec3(c.x, 0.0f, c.z) + go * (reach + 3.0f);
    }
    const float vn0 = -glm::dot(S.car.velocity(), n), vt0 = glm::length(S.car.velocity() + n * vn0);
    const float e0 = S.kinetic();
    float t_hit = -1.0f, vn_out = 0.0f;
    // (how long the car is the way it goes: the crush is what that loses)
    const auto extent = [&] { float lo = 1e9f, hi = -1e9f; for (const glm::vec3& x : S.car.nodes_world()) { const float s = glm::dot(x, n); lo = std::min(lo, s); hi = std::max(hi, s); } return hi - lo; };
    const float len0 = extent();
    float vn_was[3] = { vn0, vn0, vn0 };
    const glm::vec3 t_dir = vt0 > 0.5f ? glm::normalize(S.car.velocity() + n * vn0) : glm::vec3(0.0f);
    for (int i = 0; i < 120 * 14; ++i) {
        S.step();
        {   // (the hardest it is slowed, over three steps, in real g)
            const float vn = -glm::dot(S.car.velocity(), n);
            r.peak_g = std::max(r.peak_g, (vn_was[0] - vn) / (3.0f * kDt) / 9.81f);
            vn_was[0] = vn_was[1]; vn_was[1] = vn_was[2]; vn_was[2] = vn;
        }
        if (t_hit < 0.0f && S.car.body_contacts() > 0 && -glm::dot(S.car.velocity(), n) < vn0 - 0.5f) t_hit = S.t;
        if (t_hit >= 0.0f) {
            const float since = S.t - t_hit;
            if (since < 1.0f) vn_out = std::max(vn_out, glm::dot(S.car.velocity(), n));
            if (since < 1.5f) r.spin = std::max(r.spin, std::abs(glm::dot(S.car.angular_velocity(), S.up())));
            r.tilt = std::max(r.tilt, S.tilt_deg());
            if (std::abs(since - 0.4f) < 0.5f * kDt) { r.energy_left = S.kinetic() / e0; r.along = t_dir == glm::vec3(0.0f) ? 0.0f : glm::dot(S.car.velocity(), t_dir) / vt0; }
            if (since > 0.5f) S.car.input(0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
            if (since > 0.5f && S.at_rest()) { r.rest_s = since; break; }
            r.rest_s = since;
        }
        r.finite = r.finite && S.car.finite();
    }
    r.e = vn_out / std::max(vn0, 0.1f);
    r.dent = S.dent();
    r.crush = len0 - extent();
    if (shape) {      // (its shape now, in its own frame as built)
        const glm::mat4 P = S.car.pose();
        const glm::mat3 Rt = glm::transpose(glm::mat3(P));
        *shape = S.car.nodes_world();
        for (glm::vec3& x : *shape) x = Rt * (x - glm::vec3(P[3]));
    }
    if (over && over_pts) { over->clear(); over_pts->clear(); S.car.take_overload(*over, *over_pts, over_beams); }
    return r;
}

// ---- sideways at `kmh` (toward +x, the car facing -z) into a step of `h` (a kerb: w 0; a bank: over w metres)
struct Trip { float tilt = 0.0f, turns = 0.0f, rest_s = 0.0f, slid = 0.0f, up_end = 1.0f, jump = 0.0f, v_kerb = 0.0f; bool finite = true; };      // (v_kerb: its speed sideways when a wheel first met the kerb)
Trip trip(const char* dir, float kmh, float h, float w, int tyre_model = 0, float roll_rate = 0.0f, float run_up = 2.5f) {
    Trip r;
    Run S; S.init(dir, tyre_model);
    S.world.step_x = roll_rate != 0.0f ? 1e9f : 0.5f * S.B.track + run_up; S.world.step_h = h; S.world.step_w = w;
    S.throw_at(glm::vec3(kmh / 3.6f, 0.0f, 0.0f));
    if (roll_rate != 0.0f) { S.car.angular_impulse(S.car.inertia() * (S.fwd() * roll_rate)); S.throw_at(glm::vec3(0.0f, 2.5f, 0.0f)); }      // (a roll begun: its top going over toward +x, the way it slides; a little off the ground)
    const glm::vec3 p0 = S.car.com();
    float roll = 0.0f;
    for (int i = 0; i < 120 * 25; ++i) {
        const float vx = S.car.velocity().x;
        const int tr = S.car.trips();
        S.step();
        roll += glm::dot(S.car.angular_velocity(), S.fwd()) * kDt;
        if (r.v_kerb == 0.0f && S.car.trips() > tr) r.v_kerb = vx;
        r.tilt = std::max(r.tilt, S.tilt_deg());
        r.jump = std::max(r.jump, S.car.com().y - p0.y - h);
        if (S.t > 1.0f) S.car.input(0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
        r.rest_s = S.t;
        r.finite = r.finite && S.car.finite();
        if (S.t > 1.0f && S.at_rest()) break;
    }
    r.turns = std::abs(roll) / 6.2831853f;
    r.slid = glm::distance(S.car.com(), p0);
    r.up_end = S.up().y;
    return r;
}
}  // namespace

TEST_CASE("Repeated shell contact scuffs paint without a second structural crush", "[softpair]") {
    car_damage::State state;
    const glm::vec3 at(0.5f,0.6f,2), inward(0,0,-1);
    CHECK_FALSE(car_damage::contact_mark(state,at,inward,0,0));
    REQUIRE(car_damage::contact_mark(state,at,inward,80,2));
    REQUIRE(state.marks.size()==1);
    const auto first=state.marks.front();
    CHECK(first.scratch>0.5f);
    CHECK(first.dent>0.0f);
    CHECK(first.dent<0.03f);
    CHECK_FALSE(car_damage::contact_mark(state,at,inward,80,2));
    CHECK(state.marks.size()==1);
    CHECK(state.marks.front().dent==first.dent);
    CHECK(state.cage.pos.empty());
}

TEST_CASE("A fast brush leaves less paint damage than a loaded side scrape", "[impactpulse][car_damage]") {
    auto scrape=[](float load,float speed) {
        car_damage::State st;
        REQUIRE(car_damage::contact_mark(st,{1,.5f,0},{-1,0,0},load,speed));
        return st.marks.front();
    };
    const auto brush=scrape(5.f,27.f),drag=scrape(40.f,27.f),press=scrape(40.f,0.f);
    CHECK(brush.scratch<.1f);
    CHECK(brush.dent<.001f);
    CHECK(drag.scratch>press.scratch);
    CHECK(drag.scratch>.7f);
    CHECK(drag.dent==press.dent);
}

TEST_CASE("A flat hood gains shared vertices for buckling without holes or flipped triangles", "[softpair]") {
    struct V { glm::vec3 position,normal; glm::vec2 uv; };
    std::vector<V> vertices;
    for (float z:{-2.f,-1.f}) for (float x:{0.f,1.f})
        vertices.push_back({{x,0,z},{0,1,0},{x,z+2}});
    std::vector<uint32_t> indices={0,2,1,1,2,3};
    car_damage::refine_panels(vertices,indices,-2,2);
    REQUIRE(vertices.size()>4);
    size_t middle=0;
    for (const auto& v:vertices) {
        CHECK(glm::distance(v.uv,glm::vec2(v.position.x,v.position.z+2))<1e-5f);
        if (glm::distance(v.uv,glm::vec2(0.5f))<1e-5f) ++middle;
    }
    CHECK(middle==1);
    float area=0;
    for (size_t i=0;i<indices.size();i+=3) {
        const auto a=vertices.at(indices[i]).position,b=vertices.at(indices[i+1]).position,c=vertices.at(indices[i+2]).position;
        const float twice=glm::cross(b-a,c-a).y;
        REQUIRE(twice>0);
        area+=0.5f*twice;
    }
    CHECK(std::abs(area-1.0f)<1e-5f);
}

TEST_CASE("A buckled beam creases the skin between pillars only near the load", "[softpair]") {
    using namespace car_damage;
    const auto model=build("bus");
    State state;
    Cage c;
    c.stations=2;
    for (float z:{-1.5f,1.5f}) for (float y:{0.0f,1.0f}) for (float x:{-1.0f,1.0f})
        c.rest.push_back({x,y,z});
    c.pos=c.rest;
    c.beams.push_back({0,4,3.0f,3.0f});
    state.reset(c);
    state.cage.beams.front().rest=2.9f;
    REQUIRE(contact_mark(state,{-1,0,0},{0,0,1},75,0));
    REQUIRE(contact_mark(state,{1,0,0},{0,0,1},75,0));
    shell_damage(state,model.p.d.wheel_pos,0);
    CHECK(state.marks[0].shortening>0.09f);
    CHECK(state.marks[1].shortening==0);
}

TEST_CASE("Suspension responds to local mount shear and preserves prior damage", "[softpair]") {
    using namespace car_damage;
    Cage c;
    c.stations=2;
    for (float z:{-1.0f,1.0f}) for (float y:{0.0f,1.0f}) for (float x:{-1.0f,1.0f})
        c.rest.push_back({x,y,z});
    c.pos=c.rest;
    const glm::vec3 wheels[]={{-1,0,-1},{1,0,-1},{-1,0,1},{1,0,1}};
    State state;
    state.reset(c);
    for (auto& p:state.cage.pos) p+=glm::vec3(0.35f,0,0);
    shell_damage(state,wheels,0.4f);
    for (float hp:state.wheel_hp) CHECK(hp==kWheelHp);
    state.cage.pos[0].x+=0.18f;
    shell_damage(state,wheels,0.4f);
    const float hp=state.wheel_hp[0];
    REQUIRE(hp<kWheelHp);
    REQUIRE(hp>0);
    CHECK(std::abs(state.align[0].camber)>0.1f);
    shell_damage(state,wheels,0.4f);
    CHECK(state.wheel_hp[0]==hp);
    CHECK(state.flat==0);
    state.cage.pos[0].x+=0.06f;
    shell_damage(state,wheels,0.4f);
    CHECK(state.flat==1);
    CHECK(state.lost==0);
    state.cage.pos[0].x+=0.14f;
    shell_damage(state,wheels,0.4f);
    CHECK(state.lost==(1u<<kWheelBit));
    CHECK(state.wheel_hp[0]==0.0f);
    for (int w=1;w<4;++w) CHECK(state.wheel_hp[w]==kWheelHp);
}

TEST_CASE("Offset rear hit leaves paint and folds on both real vehicle meshes", "[softpair]") {
    Scene scene;
    std::ofstream plot;
    if (const char* path=std::getenv("HIT_PAIR_OUTPUT")) plot.open(path);
    struct Body {
        cage_car::Car car;
        car_damage::State state;
        std::vector<glm::vec3> vertices;
        std::vector<car_damage::Bind> binds;
        std::vector<car_damage::Frame> rf,nf;
        float shift=0,paint=0;
        PhysicsWorld::VehicleDesc tune{};
    } bodies[2];
    auto& a=bodies[0].car;
    auto& b=bodies[1].car;
    float nose=0;
    for (int k=0;k<2;++k) {
        auto& body=bodies[k];
        std::vector<glm::vec3> mesh;
        const auto m=build(k ? "sportscar":"jeep",0,nullptr,&mesh);
        REQUIRE(m.real);
        if (!k) nose=m.lo.z;
        body.car.init(m.p,glm::translate(glm::mat4(1),k ? glm::vec3(0.65f,0,nose-m.hi.z-0.65f):glm::vec3(0)));
        body.state.reset(car_damage::build_cage(mesh.data(),mesh.size(),m.lo,m.hi));
        body.tune=m.p.d;
        car_damage::frames(body.state.cage,true,body.rf);
        for (size_t i=0;i<mesh.size();i+=std::max(size_t(1),mesh.size()/5000)) {
            body.vertices.push_back(mesh[i]);
            body.binds.push_back(car_damage::bind_vertex(body.state.cage,body.rf,mesh[i]));
        }
        for (int i=0;i<90;++i) body.car.step(kDt,scene);
    }
    a.start_motion({0,0,-22.5f},0);
    b.start_motion({0,0,0},0);
    float peak=0,depth=0,prev=a.velocity().z,correction=0;
    for (int i=0;i<72;++i) {
        const auto s=a.step_pair(kDt,scene,b,scene);
        depth=std::max(depth,s.penetration);
        correction+=s.correction;
        if (s.contacts) {
            car_damage::contact_mark(bodies[0].state,s.skin_a,glm::transpose(a.rotation())*(-s.normal),s.strongest,s.slip);
            car_damage::contact_mark(bodies[1].state,s.skin_b,glm::transpose(b.rotation())*s.normal,s.strongest,s.slip);
        }
        if (i%2==0) continue;
        for (auto& body:bodies) {
            std::vector<float> rest;
            auto& cage=body.state.cage;
            if (body.car.take_bent(cage.pos,rest)) {
                REQUIRE(rest.size()==cage.beams.size());
                for (size_t j=0;j<rest.size();++j) cage.beams[j].rest=rest[j];
                car_damage::shell_damage(body.state,body.tune.wheel_pos,body.tune.wheel_radius);
                for (int w=0;w<4;++w) if (body.state.lost&(1u<<(car_damage::kWheelBit+w))) body.car.wheel_off(w);
            }
        }
        peak=std::max(peak,(a.velocity().z-prev)/(2*kDt*9.81f));
        prev=a.velocity().z;
        if (!plot.is_open() && i!=71) continue;
        for (int k=0;k<2;++k) {
            auto& body=bodies[k];
            const auto pose=body.car.pose();
            auto& cage=body.state.cage;
            const auto nodes=body.car.nodes_world();
            REQUIRE(nodes.size()>=cage.pos.size());
            for (size_t j=0;j<cage.pos.size();++j)
                cage.pos[j]=glm::transpose(glm::mat3(pose))*(nodes[j]-glm::vec3(pose[3]));
            car_damage::frames(cage,false,body.nf);
            for (size_t j=0;j<body.vertices.size();++j) {
                glm::vec3 pos,normal;
                float scratch;
                car_damage::deform(body.state,body.rf,body.nf,body.binds[j],body.vertices[j],{0,1,0},pos,normal,scratch);
                const float shift=glm::distance(pos,body.vertices[j]);
                if (i==71) {
                    body.shift=std::max(body.shift,shift);
                    body.paint=std::max(body.paint,scratch);
                }
                if (plot.is_open()) {
                    const glm::vec3 world=glm::vec3(pose*glm::vec4(pos,1))-a.com();
                    plot << i/2 << ' ' << k << ' ' << world.x << ' ' << world.y << ' ' << world.z << ' ' << shift << ' ' << scratch << '\n';
                }
            }
        }
    }
    std::printf("[offset] peak %.2f g depth %.4f m speed %.2f / %.2f m/s correction %.4f m\n",peak,depth,-a.velocity().z,-b.velocity().z,correction);
    for (const auto& body:bodies) {
        std::printf("[offset] max shift %.3f m scratch %.3f\n",body.shift,body.paint);
        float compression=0;
        for (const auto& mark:body.state.marks) compression=std::max(compression,mark.shortening);
        std::printf("[offset] panel compression %.4f m missing wheels %u\n",compression,unsigned(body.state.lost>>car_damage::kWheelBit));
        CHECK(compression>0.03f);
        CHECK(body.paint>0.0f);
        CHECK(body.shift>0.05f);
        CHECK(body.car.rotation()[1].y>0.9f);
    }
    CHECK(depth<0.05f);
    CHECK(correction<0.10f);
    CHECK(-b.velocity().z>3.0f);
    // Optional inspection of the full triangle meshes at the end of the run.
    // Each row preserves the source material, rest and bent position/normal, and paint loss.
    if (const char* path=std::getenv("HIT_PAIR_MESH")) {
        std::ofstream out(path);
        REQUIRE(out.is_open());
        for (int k=0;k<2;++k) {
            const auto& body=bodies[k];
            const std::string dir=k ? "assets/sportscar/" : "assets/jeep/";
            for (int part=-1;part<4;++part) {
                std::ifstream mesh(dir+(part<0 ? "body.mesh" : "wheel.mesh"));
                REQUIRE(mesh.is_open());
                std::string tag,mat;
                int triangles;
                while (mesh>>tag>>mat>>triangles) {
                    REQUIRE(tag=="mesh");
                    struct Sample { glm::vec3 position,normal; glm::vec2 uv; };
                    std::vector<Sample> samples(size_t(3*triangles));
                    std::vector<uint32_t> indices;
                    for (auto& vertex:samples) {
                        auto& p=vertex.position; auto& n=vertex.normal;
                        mesh>>p.x>>p.y>>p.z>>n.x>>n.y>>n.z>>vertex.uv.x>>vertex.uv.y;
                        indices.push_back(uint32_t(indices.size()));
                    }
                    if (part<0) car_damage::refine_panels(samples,indices,body.state.cage.rest.front().z-0.05f,
                                                           body.state.cage.rest.back().z+0.05f);
                    for (auto idx:indices) {
                        auto p=samples[idx].position, n=samples[idx].normal;
                        glm::vec3 op,on;
                        float sc=0;
                        if (part<0) {
                            const auto bind=car_damage::bind_vertex(body.state.cage,body.rf,p);
                            car_damage::deform(body.state,body.rf,body.nf,bind,p,n,op,on,sc);
                        } else {
                            const auto& al=body.state.align[part];
                            const auto local=glm::inverse(body.car.pose())*body.car.wheel(part).xf;
                            auto rotation=glm::rotate(glm::mat4(1),-al.toe,glm::vec3(0,1,0));
                            rotation=glm::rotate(rotation,-al.camber,glm::vec3(0,0,1));
                            if (part%2) { p.x=-p.x; n.x=-n.x; }
                            const auto r=glm::mat3(rotation)*glm::mat3(local);
                            op=glm::vec3(local[3])+r*p;
                            on=r*n;
                            p+=body.tune.wheel_pos[part];
                            if (body.car.wheel_is_off(part)) op=glm::vec3(0);
                        }
                        out<<k<<' '<<mat;
                        for (const auto& a:{p,n,op,on}) out<<' '<<a.x<<' '<<a.y<<' '<<a.z;
                        out<<' '<<sc<<'\n';
                    }
                    REQUIRE_FALSE(mesh.fail());
                }
            }
        }
    }
}

TEST_CASE("A new partner cannot inherit a previous frontal contact", "[softpair][contactcache]") {
    using Car = cage_car::Car;
    const auto model = build("saloon");
    Scene road;
    Car driver, other, distant;
    const auto start = glm::rotate(glm::translate(glm::mat4(1), {0,0,2*model.lo.z-.20f}),
                                   glm::radians(180.f), glm::vec3(0,1,0));
    const auto far = glm::translate(glm::mat4(1), {35,0,15});
    driver.init(model.p, glm::mat4(1));
    other.init(model.p, start);
    distant.init(model.p, far);
    for (int i=0; i<45; ++i) { driver.step(kDt,road); other.step(kDt,road); }
    driver.start_motion({0,0,-12}, 0);
    bool contacted = false;
    for (int i=0; i<20 && !contacted; ++i) {
        const auto h = driver.step_pair(kDt,road,other,road);
        contacted = h.centred && h.contacts > 0;
    }
    REQUIRE(contacted);
    SECTION("same index but a different vehicle") {
        const auto h = driver.step_pair(kDt,road,distant,road);
        CHECK(h.contacts == 0);
        CHECK_FALSE(h.centred);
        CHECK(glm::length(h.anchor_normal) == 0.f);
    }
    SECTION("the same vehicle after teleport") {
        other.teleport(far);
        const auto h = driver.step_pair(kDt,road,other,road);
        CHECK_FALSE(h.centred);
        CHECK(h.contacts == 0);
    }
    SECTION("the pair stays together after changing the order") {
        Car* group[]{&other,&distant,&driver};
        cage_car::World* worlds[]{&road,&road,&road};
        const auto result = Car::step_group(kDt,group,worlds,3);
        CHECK(result.edge[0][2].centred);
        CHECK_FALSE(result.edge[0][1].centred);
        CHECK_FALSE(result.edge[1][2].centred);
        CHECK(result.edge[0][2].normal.z > .8f);
    }
}

TEST_CASE("Moving shuttles deflect oblique hits without passing through the striker", "[softpair][movingbus]") {
    const auto striker = build("saloon"), bus = build("bus");
    REQUIRE(striker.real);
    REQUIRE(bus.real);
    float maxDepth=0, maxEnergy=0, minSeparation=100, maxLift=0;
    for (float dt : {1.f/30, 1.f/120}) for (float dir : {-1.f, 1.f})
    for (float side : {-1.f, 1.f}) for (float target : {-4.f, 0.f, 4.f}) {
        Scene road;
        cage_car::Car a,b;
        a.init(striker.p, glm::mat4(1));
        const auto p = glm::translate(glm::mat4(1), {target,0,striker.lo.z-bus.hi.x-.7f});
        b.init(bus.p, glm::rotate(p,side*glm::radians(90.f),glm::vec3(0,1,0)));
        for (int i=0; i<60; ++i) { a.step(kDt,road); b.step(kDt,road); }
        a.start_motion({dir*8.f,0,-38},0);
        b.start_motion({-side*14.f,0,0},0);
        const float initial = a.energy()+b.energy(), y = a.com().y;
        float depth=0, impulse=0, gap=100, peak=0, lift=0;
        for (int tick=0; tick<int(.50f/dt); ++tick) {
            const auto h = a.step_pair(dt,road,b,road);
            depth = std::max(depth,h.penetration);
            impulse += h.impulse;
            peak = std::max(peak,(a.energy()+b.energy())/initial);
            lift = std::max(lift,a.com().y-y);
            gap = std::min(gap,side*glm::dot(b.rotation()[0],b.com()-a.com()));
        }
        CAPTURE(dt,dir,side,target,depth,gap,lift,peak);
        CHECK(a.finite());
        CHECK(b.finite());
        CHECK(a.resets()+b.resets()==0);
        CHECK(impulse>1000);
        CHECK(peak<1.05f);
        CHECK(gap>1.f);
        CHECK(depth<.10f);
        CHECK(lift<.60f);
        maxDepth=std::max(maxDepth,depth);
        maxEnergy=std::max(maxEnergy,peak);
        maxLift=std::max(maxLift,lift);
        minSeparation=std::min(minSeparation,gap);
    }
    std::printf("[movingbus] peak depth %.4f, energy ratio %.4f, minimum gap %.3f, maximum lift %.3f\n",
                maxDepth,maxEnergy,minSeparation,maxLift);
}

TEST_CASE("Long shuttle sides stop the car at the doors and at both axles", "[softpair][busimpact]") {
    const auto striker=build("saloon"), bus=build("bus");
    REQUIRE(striker.real);
    REQUIRE(bus.real);
    for (float dt:{kDt,1.f/30}) for (float speed:{18.f,45.f}) for (float side:{-1.f,1.f})
    for (float x:{-4.f,0.f,4.f}) {
        CAPTURE(dt,speed,side,x);
        Scene road;
        cage_car::Car a,b;
        a.init(striker.p,glm::mat4(1));
        const auto pose=glm::translate(glm::mat4(1),{x,0,striker.lo.z-bus.hi.x-.8f});
        b.init(bus.p,glm::rotate(pose,side*glm::radians(90.f),glm::vec3(0,1,0)));
        for (int i=0;i<60;++i) { a.step(kDt,road); b.step(kDt,road); }
        a.start_motion({0,0,-speed},0);
        const float initial=a.energy()+b.energy();
        float depth=0,impulse=0,gap=100,peak=0,push=0;
        for (int tick=0;tick<int(.55f/dt);++tick) {
            const auto hit=a.step_pair(dt,road,b,road);
            REQUIRE(a.finite());
            REQUIRE(b.finite());
            peak=std::max(peak,(a.energy()+b.energy())/initial);
            depth=std::max(depth,hit.penetration);
            gap=std::min(gap,side*glm::dot(b.rotation()[0],b.com()-a.com()));
            impulse+=hit.impulse;
            push=std::max(push,-b.velocity().z);
        }
        std::printf("[busimpact] %.0f Hz %+.0f m/s x %+.1f depth %.4f gap %.2f peak %.4f impulse %.0f push %.2f\n",
            1/dt,speed*side,x,depth,gap,peak,impulse,push);
        CHECK(a.resets()+b.resets()==0);
        CHECK(peak<1.05f);
        CHECK(impulse>1000);
        CHECK(gap>1.0f);
        CHECK(push>.10f);
        CHECK(depth<.10f);
    }
}

TEST_CASE("Impact motion with mirrored offsets and glancing approaches", "[softpair][crashmotion]") {
    const auto car=build("saloon");
    for (const char* name:{"saloon","sportscar","jeep","van","truck"}) {
        const auto target=build(name);
        REQUIRE(target.real);
        for (bool front:{false,true}) for (float x:{0.f,.85f,1.42f,1.65f}) {
            for (float sign:{-1.f,1.f}) {
                if (x==0 && sign<0) continue;
                Scene scene;
                cage_car::Car a,b;
                a.init(car.p,glm::mat4(1));
                const auto p=glm::translate(glm::mat4(1),{sign*x,0,car.lo.z+(front?target.lo.z:-target.hi.z)-.4f});
                b.init(target.p,front ? glm::rotate(p,glm::radians(180.f),glm::vec3(0,1,0)):p);
                for (int i=0;i<60;++i) {a.step(kDt,scene); b.step(kDt,scene);}
                a.start_motion({0,0,-26},0);
                b.start_motion({0,0,front?10.f:-6.f},0);
                const float energy0=a.energy()+b.energy();
                float impulse=0,depth=0,up=1,spin=0,peak=0,rise=0,vertical=0;
                float ay=0,by=0,side=0,gap=100;
                const float baseA=a.com().y,baseB=b.com().y;
                for (int i=0;i<120;++i) {
                    const auto h=a.step_pair(kDt,scene,b,scene);
                    REQUIRE(a.finite());
                    REQUIRE(b.finite());
                    impulse+=h.impulse;
                    depth=std::max(depth,h.penetration);
                    peak=std::max(peak,(a.energy()+b.energy())/energy0);
                    gap=std::min(gap,a.com().z-b.com().z);
                    up=std::min({up,a.rotation()[1].y,b.rotation()[1].y});
                    rise=std::max({rise,a.com().y-baseA,b.com().y-baseB});
                    vertical=std::max({vertical,a.velocity().y,b.velocity().y});
                    spin=std::max({spin,glm::length(a.angular_velocity()),glm::length(b.angular_velocity())});
                    if (i==47) {
                        ay=glm::degrees(std::atan2(a.rotation()[2].x,a.rotation()[2].z));
                        const float dir=front?-1.f:1.f;
                        by=glm::degrees(std::atan2(dir*b.rotation()[2].x,dir*b.rotation()[2].z));
                        side=b.com().x-a.com().x-sign*x;
                    }
                }
                std::printf("[motion] %s %s %.2f yaw %.2f %.2f side %.2f spin %.2f up %.3f rise %.3f vy %.2f depth %.4f gap %.2f peak %.4f J %.0f\n",
                    name,front?"front":"rear",sign*x,ay,by,side,spin,up,rise,vertical,depth,gap,peak,impulse);
                CAPTURE(name,front,x,sign,depth,ay,by);
                CHECK(depth<.10f);
                CHECK(up>.90f);
                CHECK(vertical<1.5f);
                if (x==0) CHECK(std::max(std::abs(ay),std::abs(by))<3.f);
                if (x>0) CHECK(side*sign>0);
                if (std::string_view(name)=="saloon" && x>=1.42f && front) CHECK(ay*sign<-12.f);
                CHECK(a.resets()+b.resets()==0);
                CHECK(peak<1.05f);
                CHECK(impulse>0);
            }
        }
    }
}

TEST_CASE("Offset frontal impacts and a second hit on the same damaged nose", "[softpair][offsetimpact]") {
    const auto striker=build("jeep");
    for (const char* model : {"jeep","sportscar","saloon","van","truck","bus"}) {
        const auto target=build(model);
        for (float lateral : {-1.1f,0.65f,1.1f}) {
            std::vector<glm::vec3> saved;
            std::vector<float> rest;
            for (int hit=1;hit<=2;++hit) {
                CAPTURE(model,lateral,hit);
                Scene scene;
                cage_car::Car a,b;
                a.init(striker.p,glm::mat4(1));
                auto pose=glm::translate(glm::mat4(1),{lateral,0,striker.lo.z+target.lo.z-0.8f});
                b.init(target.p,glm::rotate(pose,3.14159265f,glm::vec3(0,1,0)));
                if (hit==2) {
                    b.set_shape(rest,saved);
                    CHECK(b.max_beam_strain()<0.001f);
                }
                for (int i=0;i<60;++i) {a.step(kDt,scene); b.step(kDt,scene);}
                CHECK(glm::length(b.velocity())<1.0f);
                a.start_motion({0,0,-24},0);
                b.start_motion({0,0,12},0);
                float depth=0,drift=0,peak=0,up=1,impulse=0;
                for (int i=0;i<144;++i) {
                    const auto s=a.step_pair(kDt,scene,b,scene);
                    depth=std::max(depth,s.penetration);
                    drift+=s.correction;
                    impulse+=s.impulse;
                    peak=std::max(peak,glm::length(a.velocity()-b.velocity()));
                    up=std::min(up,std::min(a.rotation()[1].y,b.rotation()[1].y));
                    REQUIRE(a.finite()); REQUIRE(b.finite());
                }
                std::printf("[offset] %s %.2f hit %d depth %.3f drift %.3f peak %.2f up %.3f impulse %.0f\n",
                    model,lateral,hit,depth,drift,peak,up,impulse);
                CHECK(a.resets()+b.resets()==0);
                CHECK(impulse>1000);
                CHECK(depth<0.10f);
                CHECK(peak<37.0f);
                CHECK(up>0.75f);
                if (hit==1) REQUIRE(b.take_bent(saved,rest));
            }
        }
    }
}

static std::vector<Kind> tuned_fleet() {
    std::vector<Kind> fleet(std::begin(kKinds),std::end(kKinds));
    fleet.insert(fleet.end(), {{"police","car.json",1750},{"estate","car.json",1700},
                              {"ambulance","car.json",2400},{"tipper","car.json",7500},{"towtruck","car.json",6200},{"roller","car.json",10000},
                              {"tug","car.json",8000},{"refueller","car.json",16000},{"crashtender","car.json",18000},
                              {"apex8","car.json",825},{"comet27","car.json",1325},
                              {"strada","car.json",1360},{"faro","car.json",1180},{"quill","car.json",1695},
                              {"mesa","car.json",2110},{"luma","car.json",1025}});
    return fleet;
}

TEST_CASE("Every vehicle uses its own wheel shoulders, engine end and mark range", "[fleetdamage][car_damage]") {
    using namespace car_damage;
    const auto fleet=tuned_fleet();
    REQUIRE(fleet.size()==std::size(car_structure::fleet));
    int rear_count=0,long_count=0;
    for (const auto& model:fleet) {
        const auto car=build(model.dir,1,&model);
        const auto& d=car.p.d;
        CAPTURE(model.dir,car.lo.z,car.hi.z);
        REQUIRE(car.real);
        REQUIRE(d.structure.model==model.dir);
        std::ifstream input(std::string("assets/")+model.dir+"/"+model.json);
        std::stringstream json;
        json<<input.rdbuf();
        const auto js=json.str();
        Pieces pc;
        pc.wheel_width=json_num(js,"wheel_width",d.wheel_width);
        pc.wheel_r=d.wheel_radius;
        pc.rear_width=json_num(js,"wheel_width_rear",0.f);
        pc.rear_r=json_num(js,"wheel_radius_rear",0.f);
        pc.rear_engine=d.rear_engine;
        REQUIRE(pc.wheel_width>0.f);
        const char* hubs[]={"front_left","front_right","rear_left","rear_right"};
        for (int w=0;w<4;++w) {
            pc.wheel[w]=json_vec3(js,hubs[w],glm::vec3(0));
            REQUIRE(std::abs(pc.wheel[w].x)>.1f);
        }
        for (int w=0;w<4;++w) {
            const float width=pc.tyre_width(w),radius=pc.tyre_radius(w);
            CAPTURE(w,radius,width,pc.wheel[w].x);
            CHECK(width==json_num(js,w<2 ? "wheel_width":"wheel_width_rear",pc.wheel_width));
            CHECK(radius==json_num(js,w<2 ? "wheel_radius":"wheel_radius_rear",pc.wheel_r));
            const glm::vec3 out(w%2 ? 1.f:-1.f,0,0);
            auto strike=[&](float gap) {
                State state;
                state.reset(car.cage);
                hit(state,pc,pc.wheel[w]+out*(.5f*width+gap),-out,11,0,1,false);
                return state;
            };
            const auto direct=strike(0),glance=strike(.22f),clear=strike(.51f);
            CHECK(direct.wheel_hp[w]<glance.wheel_hp[w]);
            CHECK(glance.wheel_hp[w]<kWheelHp);
            CHECK(clear.wheel_hp[w]==kWheelHp);
            CHECK(std::abs(direct.align[w].toe)>std::abs(glance.align[w].toe));
            CHECK(std::abs(glance.align[w].toe)>0.f);
            CHECK(clear.align[w].toe==0.f);
            CHECK(clear.align[w].camber==0.f);
            State tyre;
            tyre.reset(car.cage);
            const auto shoulder=pc.wheel[w]+out*(.5f*width);
            CHECK(shot(tyre,pc,shoulder+out*.08f,-out).tyre==-1);
            CHECK(shot(tyre,pc,shoulder,-out).tyre==w);
            tyre.reset(car.cage);
            const auto tread=pc.wheel[w]+glm::vec3(0,radius,0);
            CHECK(shot(tyre,pc,tread+glm::vec3(0,.08f,0),{0,-1,0}).tyre==-1);
            CHECK(shot(tyre,pc,tread,{0,-1,0}).tyre==w);
            for (int other=0;other<4;++other) if (other!=w) {
                CHECK(direct.wheel_hp[other]==kWheelHp);
                CHECK(direct.align[other].toe==0.f);
            }
        }
        const auto name=d.structure.model;
        CHECK(pc.rear_engine==(name=="sportscar" || name=="strada" || name=="bus" || name=="apex8"));
        rear_count+=pc.rear_engine;
        long_count+=std::max(-car.lo.z,car.hi.z)>3.175f;
        const float middle=.5f*(car.lo.z+car.hi.z);
        CHECK((pc.engine_z(car.lo.z,car.hi.z,.25f)>middle)==pc.rear_engine);
        CHECK(pc.engine_cover()==(pc.rear_engine ? kBoot:kBonnet));
        State panel;
        panel.reset(car.cage);
        const auto low=glm::vec3(0,car.lo.y+.15f,0);
        const auto tank=shot(panel,pc,low+glm::vec3(0,0,pc.rear_engine ? middle:car.hi.z),{0,0,-1});
        CHECK(tank.tank);
        CHECK_FALSE(tank.bay);
        for (bool rear:{false,true}) {
            State s;
            s.reset(car.cage);
            const glm::vec3 point(0,car.lo.y+.3f,rear ? car.hi.z:car.lo.z);
            const glm::vec3 inward(0,0,rear ? -1.f:1.f);
            CHECK(shot(panel,pc,point,inward).bay==(rear==pc.rear_engine));
            if (rear==pc.rear_engine) {
                State burst;
                burst.reset(car.cage);
                for (int i=0;i<12;++i) shot(burst,pc,point,inward);
                CHECK(burst.burn>0.f);
                CHECK(burst.burn<crashfx::kFuelIgnition);
                CHECK_FALSE(burst.exploded);
            }
            State diagonal;
            diagonal.reset(car.cage);
            hit(diagonal,pc,point,.6f*inward+glm::vec3(.8f,0,0),26,0,1,true);
            CHECK(diagonal.fire==0);
            hit(s,pc,point,inward,26,0,1,true,.60f);
            CHECK((s.fire!=0)==(rear==pc.rear_engine));
            REQUIRE_FALSE(s.marks.empty());
            s.windows=0x25;
            const auto bytes=encode(s,7);
            State copy;
            copy.reset(car.cage);
            uint8_t id=0;
            REQUIRE(decode(bytes.data(),bytes.size(),id,copy));
            CHECK(id==7);
            CHECK(copy.windows==s.windows);
            CHECK(copy.fire==s.fire);
            REQUIRE(copy.marks.size()==s.marks.size());
            for (size_t i=0;i<s.marks.size();++i) {
                CHECK(std::abs(copy.marks[i].p.z-s.marks[i].p.z)<=.0313f);
                CHECK(std::abs(copy.marks[i].p.y-s.marks[i].p.y)<=.0251f);
                CHECK(std::abs(copy.marks[i].p.x-s.marks[i].p.x)<=.0126f);
            }
        }
    }
    CHECK(long_count>0);
    std::printf("[fleetdamage] %zu bodies, %zu wheel positions, %d rear engines, %d long bodies\n",
                fleet.size(),fleet.size()*4,rear_count,long_count);
}

namespace paint_shader {
using std::clamp;
using std::max;
using std::sqrt;
#include "../shaders/car_paint.glsl"
}

TEST_CASE("Water glosses sound paint without polishing out deep scrapes", "[carpaint][wetcar]") {
    using paint_shader::car_wet_roughness;
    float previous=0;
    for (int code : {2,4,7,12,16,19}) {
        const float dry=code/31.f;
        const float damp=car_wet_roughness(dry,.5f);
        const float wet=car_wet_roughness(dry,1.f);
        CHECK(car_wet_roughness(dry,0.f)==dry);
        CHECK(damp<dry);
        CHECK(wet<damp);
        CHECK(wet>previous);
        previous=wet;
    }
    CHECK(car_wet_roughness(2.f/31.f,1.f)==Catch::Approx(.025f));
    CHECK(car_wet_roughness(.6f,1.f)>.45f);
}

TEST_CASE("A wider paint highlight conserves light and cannot brighten at its centre", "[carpaint]") {
    using namespace paint_shader;
    for (float roughness : {.025f,2.f/31.f,4.f/31.f,.24f,.6f}) {
        float previous=1.e6f;
        for (float variance : {0.f,.000015f,.00005f,.00016f,.00032f,.00064f}) {
            CAPTURE(roughness,variance);
            const float width=car_coat_width(roughness*roughness,variance);
            const float peak=car_coat_ggx_pi(1.f,width);
            CHECK(peak<previous);
            CHECK(peak<2800.f);
            previous=peak;
            // Integrate D cos(theta) over the hemisphere. Uniform steps in
            // sin(theta) resolve the narrow central peak of a polished coat.
            constexpr int steps=2048;
            double energy=0;
            for (int i=0;i<steps;++i) {
                const double s=(i+.5)/steps;
                const float nh=float(std::sqrt(1.-s*s));
                energy+=2.*s*car_coat_ggx_pi(nh,width)/steps;
            }
            CHECK(energy==Catch::Approx(1.).margin(.001));
        }
    }
}

TEST_CASE("Northbank graphics follow the body coat without inheriting metal flakes", "[carpaint][racecars]") {
    using namespace car_paint;
    constexpr int paints[]={satin,metallic,solid,metallic,metallic,metallic,metallic,
                            solid,solid,solid,solid,solid,solid,solid};
    REQUIRE(std::size(paints)==northbank::bay_count);
    for (int bay=0;bay<northbank::bay_count;++bay) {
        CAPTURE(bay);
        const int finish=northbank::body_finish(bay);
        const auto body=livery(finish,true), graphic=livery(finish,false);
        CHECK(body.albedo==paints[bay]);
        CHECK(body.normal==(paints[bay]==satin ? satin:metallic));
        CHECK(graphic.normal==body.normal);
        CHECK(graphic.albedo==(paints[bay]==satin ? satin:solid));
    }
}

TEST_CASE("A fire strips paint once and repair recovers every material slot", "[carpaint]") {
    struct Part {
        int tex_albedo,tex_normal;
        glm::vec3 tint{.7f,.4f,.1f},fallback{.3f,.2f,.05f};
    };
    std::vector<Part> parts={{-6,-6},{-6,-13},{-13,-13},{-14,-14},{-15,-15},{-19,-20},{-6,-6}};
    const auto original=parts;
    car_paint::Scorch scorch;
    for (int cycle=0;cycle<2;++cycle) {
        scorch.apply(parts,1,5);
        scorch.apply(parts,1,5);
        REQUIRE(scorch.saved.size()==5);
        for (size_t i=0;i<parts.size();++i) {
            CAPTURE(cycle,i);
            const auto& g=parts[i];
            const auto& o=original[i];
            const bool hit=i>=1 && i<=5, stripped=hit && i!=5;
            CHECK(g.tint==(hit ? o.tint*.10f+glm::vec3(.012f):o.tint));
            CHECK(g.fallback==(hit ? o.fallback*.10f+glm::vec3(.012f):o.fallback));
            CHECK(g.tex_albedo==(stripped ? -1:o.tex_albedo));
            CHECK(g.tex_normal==(stripped ? -1:o.tex_normal));
        }
        scorch.restore(parts,1);
        CHECK(scorch.saved.empty());
        for (size_t i=0;i<parts.size();++i) {
            CAPTURE(cycle,i);
            CHECK(parts[i].tint==original[i].tint);
            CHECK(parts[i].fallback==original[i].fallback);
            CHECK(parts[i].tex_albedo==original[i].tex_albedo);
            CHECK(parts[i].tex_normal==original[i].tex_normal);
        }
    }
}

TEST_CASE("Northbank fields six distinct race cars in the player's class and keeps race control separate", "[racecars]") {
    using namespace northbank;
    CHECK_FALSE(entrant(-1));
    CHECK_FALSE(entrant(course_bay));
    CHECK_FALSE(entrant(bay_count));
    CHECK(field(formula_bay)[2]==formula_bay);
    CHECK(field(coupe_bay)[2]==coupe_bay);
    for (int bay=0;bay<bay_count;++bay) {
        CAPTURE(bay);
        const auto& car=entries[bay];
        CHECK(std::string(car.model())==(car.formula ? "assets/apex8":"assets/comet27"));
        CHECK(car.number>0);
        CHECK(car.number<=(car.formula ? 9:99));
        for (int other=0;other<bay;++other) {
            CHECK(car.number!=entries[other].number);
            CHECK(glm::distance(garage(bay),garage(other))>5.5f);
        }
        if (bay==course_bay) continue;
        REQUIRE(entrant(bay));
        CHECK(glm::distance(garage(bay),glm::vec2(-46,24))<51.f);
        const auto grid=field(bay);
        REQUIRE(grid.back()==course_bay);
        CHECK(std::count(grid.begin(),grid.end(),bay)==1);
        for (int i=0;i<6;++i) {
            REQUIRE(entrant(grid[i]));
            CHECK(entries[grid[i]].formula==car.formula);
            CHECK(std::count(grid.begin(),grid.end(),grid[i])==1);
        }
    }
}

TEST_CASE("A torn upright drains its brake circuit across a driver change", "[brakedamage][drivebreak]") {
    Scene floor;
    const auto model=build("saloon");
    const float grip[]{1,1,1,1},drag[4]{};
    // Keep the wheels off the floor to isolate brake work from tyre contact.
    const auto stand=glm::translate(glm::mat4(1),{0,20,0});
    for (bool folded:{false,true}) {
        CAPTURE(folded);
        cage_car::Car car;
        car.init(model.p,stand);
        PhysicsWorld::WheelFit fit[4]{};
        if (folded) fit[0].hub_bend.x=.80f;
        car.set_surface(grip,drag,fit);
        REQUIRE(car.corner(0).failures==0);
        car.wheel_off(0);
        car.start_motion({0,0,-12},0);
        car.input(0,0,1,0,0);
        for (int i=0;i<60;++i) car.step(kDt,floor);
        WheelHistory history[4];
        car_lattice::Record dents{};
        REQUIRE(car.read_history(history,dents));
        CHECK(history[0].disc==24.f);
        CHECK(history[3].disc>24.f);
        CHECK(history[3].fluid==1.f);
        if (!folded) {
            CHECK(history[0].failures==0);
            CHECK(history[0].fluid==1.f);
            continue;
        }
        CHECK((history[0].failures & WheelHistory::hose)!=0);
        CHECK((history[0].failures & WheelHistory::shaft)!=0);
        CHECK(history[0].fluid==Catch::Approx(.58f).margin(.01f));

        cage_car::Car next;
        next.init(model.p,stand);
        for (int w=0;w<4;++w) fit[w].history=history[w];
        next.set_surface(grip,drag,fit);
        next.wheel_off(0);
        CHECK(next.corner(0).fluid==history[0].fluid);
        next.input(0,0,1,0,0);
        for (int i=0;i<90;++i) next.step(kDt,floor);
        REQUIRE(next.corner(0).fluid==0.f);
        const float rear=next.corner(3).disc;
        next.start_motion({0,0,-12},0);
        for (int i=0;i<15;++i) next.step(kDt,floor);
        CHECK(next.corner(3).disc<=rear);
        // The rear cable can still stop the wheel on the drained diagonal.
        next.input(0,0,0,1,0);
        for (int i=0;i<15;++i) next.step(kDt,floor);
        CHECK(next.corner(3).disc>rear);
    }
}

TEST_CASE("A burnout cannot hold the front brake on a dry circuit", "[brakedamage]") {
    Scene floor;
    const float grip[]{1,1,1,1},drag[4]{};
    cage_car::Car car;
    car.init(build("saloon").p,glm::mat4(1));
    PhysicsWorld::WheelFit fit[4]{};
    fit[3].history.failures=WheelHistory::hose;
    fit[3].history.fluid=0.f;
    car.set_surface(grip,drag,fit);
    car.start_motion({0,0,-2.5f},0);
    car.set_burnout(true);
    car.input(1,0,1,0,1);
    for (int i=0;i<30;++i) car.step(kDt,floor);
    CHECK(car.corner(0).disc==24.f);
    CHECK(car.corner(1).disc>24.f);
    CHECK(car.corner(2).disc==24.f);
    CHECK(car.corner(3).disc==24.f);
}

TEST_CASE("A leaking brake circuit leaves the car steerable during an emergency stop", "[brakedamage][splitbrake]") {
    Scene floor;
    const float grip[]{1,1,1,1},drag[4]{};
    for (const auto& model:tuned_fleet()) {
        const std::string kind(model.dir);
        auto m=build(model.dir,1,&model);
        REQUIRE(m.real);
        if (kind=="apex8" || kind=="comet27") northbank::race_tune(m.p.d,kind=="apex8");
        m.p.d.stability=tyre::kind_stability(model.dir);
        const bool roller=kind=="roller";
        if (roller) {
            // The works roller has two driven drums and tops out at 17 km/h.
            auto& d=m.p.d;
            d.front_drive=.50f; d.wheel_mass=400.f; d.brake_torque=24000.f; d.grip=.75f;
            d.suspension_rest=.06f; d.suspension_travel_up=d.suspension_travel_down=.03f;
            d.suspension_hz=3.2f; d.suspension_damping=.75f; d.antiroll=40000.f;
            d.gears={2.f,1.4f}; d.final_drive=24.5f; d.engine_max_rpm=2600.f;
            d.engine_idle_rpm=850.f; d.engine_inertia=1.f; d.engine_torque=380.f;
        }
        struct Stop { float distance,x; };
        auto stop=[&](int side,float fluid,float steer=0.f) {
            CAPTURE(kind,side,fluid,steer);
            cage_car::Car car;
            car.init(m.p,glm::mat4(1));
            PhysicsWorld::WheelFit fit[4]{};
            if (side>=0) {
                fit[side].history.failures=WheelHistory::hose;
                fit[side].history.fluid=fluid;
            }
            car.set_surface(grip,drag,fit);
            for (int i=0;i<60;++i) car.step(kDt,floor);
            car.start_motion({0,0,roller ? -4.5f:-100.f/3.6f},0);
            car.input(0,steer,1,0,0);
            float peak=0,lateral=0,turn=0,distance=0;
            for (int i=0;i<900 && glm::length(car.velocity())>.35f;++i) {
                if (i==60 && steer!=0.f) car.input(0,0,1,0,0);
                distance+=glm::length(car.velocity())*kDt;
                car.step(kDt,floor);
                peak=std::max(peak,std::abs(car.angular_velocity().y));
                turn=std::max(turn,std::abs(std::atan2(car.rotation()[2].x,car.rotation()[2].z)));
                lateral=std::max(lateral,std::abs(car.com().x));
            }
            std::printf("[brakedamage] %s %d %.1f steer %.2f distance %.2f yaw %.3f angle %.3f drift %.2f x %.2f speed %.3f\n",
                        model.dir,side,fluid,steer,distance,peak,turn,lateral,car.com().x,glm::length(car.velocity()));
            REQUIRE(car.finite());
            CHECK(car.resets()==0);
            CHECK(glm::length(car.velocity())<=.35f);
            if (steer==0.f) {
                CHECK(peak<.13f);
                CHECK(turn<.14f);
                CHECK(lateral<(side<0 ? .10f:2.f));
            }
            if (side>=0) {
                CHECK(car.corner(side).fluid<=(roller ? .65f:0.f));
                CHECK(car.corner(1-side).fluid==1.f);
                if (fluid==0.f) {
                    CHECK(car.corner(side).disc==24.f);
                    CHECK(car.corner(3-side).disc==24.f);
                    CHECK(car.corner(1-side).disc>24.f);
                }
            }
            return Stop{distance,car.com().x};
        };
        const auto healthy=stop(-1,1.f),left=stop(0,0.f),right=stop(1,0.f),leak=stop(0,1.f);
        CAPTURE(kind,healthy.distance,left.distance,right.distance,leak.distance);
        CHECK(std::abs(left.x+right.x)<.25f);
        CHECK(std::abs(left.distance-right.distance)<.02f*left.distance);
        CHECK(left.distance>1.2f*healthy.distance);
        CHECK(left.distance<2.1f*healthy.distance);
        if (!roller) CHECK(leak.distance>1.08f*healthy.distance);
        CHECK(leak.distance<.95f*left.distance);
        if (kind=="saloon") {
            CHECK(left.x>0.f);
            CHECK(stop(0,0.f,-.10f).x<0.f);
        }
    }
}

TEST_CASE("Hard braking across a slippery shoulder leaves room to steer", "[splitbrake]") {
    Scene floor;
    for (const Kind model : {kKinds[1],kKinds[3],kKinds[6],Kind{"apex8","car.json",825.f},Kind{"comet27","car.json",1325.f}}) {
        const std::string kind(model.dir);
        auto b=build(model.dir,1,&model);
        REQUIRE(b.real);
        if (kind=="apex8" || kind=="comet27") northbank::race_tune(b.p.d,kind=="apex8");
        b.p.d.stability=tyre::kind_stability(model.dir);
        auto stop=[&](float low,bool mirror,float steering=0.f) {
            CAPTURE(kind,low,mirror,steering);
            cage_car::Car car;
            car.init(b.p,glm::mat4(1));
            for (int i=0;i<60;++i) car.step(kDt,floor);
            const float l=mirror ? 1.f:low,r=mirror ? low:1.f;
            const float grip[]{l,r,l,r},drag[4]{};
            car.set_surface(grip,drag);
            car.start_motion({0,0,-28},0);
            car.input(0,steering,1,0,0);
            float peak=0,lateral=0,turn=0;
            for (int i=0;i<180;++i) {
                car.step(kDt,floor);
                peak=std::max(peak,std::abs(car.angular_velocity().y));
                turn=std::max(turn,std::abs(std::atan2(car.rotation()[2].x,car.rotation()[2].z)));
                lateral=std::max(lateral,std::abs(car.com().x));
            }
            std::printf("[splitbrake] %s grip %.2f/%.2f steer %.2f speed %.3f yaw %.3f angle %.3f drift %.3f\n",
                        model.dir,l,r,steering,glm::length(car.velocity()),peak,turn,lateral);
            REQUIRE(car.finite());
            REQUIRE(car.resets()==0);
            if (steering==0) {
                CHECK(turn<(low==1.f ? .02f:.23f));
                CHECK(peak<.30f);
                CHECK(lateral<(low==1.f ? .05f:1.95f));
                CHECK(glm::length(car.velocity())<(low==1.f ? 13.f:low>.25f ? 19.f:21.2f));
            }
            return car.com().x;
        };
        stop(1.f,false);
        const auto right=stop(.38f,false);
        const auto left=stop(.38f,true);
        CHECK(right>0);
        CHECK(left<0);
        CHECK(std::abs(left+right)<.25f);
        const auto severe_right=stop(.16f,false);
        const auto severe_left=stop(.16f,true);
        CHECK(std::abs(severe_left+severe_right)<.25f);
        if (kind=="saloon") {
            const float corrected=stop(.38f,false,-.18f);
            CHECK(corrected<0);
        }
    }
}

TEST_CASE("Northbank racers launch on slicks and brake with their own cage and gearbox", "[racecars]") {
    for (const auto& spec:tuned_fleet()) {
        const auto model=std::string(spec.dir);
        if (model!="apex8" && model!="comet27") continue;
        CAPTURE(model);
        const bool open=model=="apex8";
        CHECK(std::filesystem::exists(northbank::sound_set(model)));
        const auto dir=std::filesystem::path("assets")/model;
        for (const char* file:{"wheel.mesh","wheel_rear.mesh","steering.mesh"})
            REQUIRE(std::filesystem::file_size(dir/file)>30000);
        auto m=build(spec.dir,0,&spec);
        REQUIRE(m.real);
        auto& d=m.p.d;
        const auto tune=npc::car_handling(spec.dir);
        REQUIRE(tune!=nullptr);
        northbank::race_tune(d,open);
        CHECK(d.mass==spec.mass);
        CHECK(d.gears.size()==(open ? 7u:6u));
        CHECK(d.engine_max_rpm==(open ? 12000.f : 8100.f));
        if (open) {
            CHECK(d.shift_up_rpm(1.f)>11700.f);
            CHECK(d.shift_up_rpm(1.f)<d.engine_max_rpm);
        }
        CHECK(d.rear_engine==d.structure.aft);
        CHECK(d.front_weight==tune->front_weight);
        CHECK(d.suspension_hz==tune->spring_hz);
        CHECK(d.com_height==tune->com_height);
        d.suspension_travel_up=tune->travel_up*d.wheel_radius;
        d.suspension_travel_down=tune->travel_down*d.wheel_radius;
        Scene floor;
        cage_car::Car car;
        car.init(m.p,glm::mat4(1));
        for (int i=0;i<120;++i) car.step(kDt,floor);
        car.input(1,0,0,0,1);
        float peak_rpm=0.f;
        for (int i=0;i<600;++i) {
            car.step(kDt,floor);
            peak_rpm=std::max(peak_rpm,car.rpm());
        }
        if (open) {
            CHECK(peak_rpm>11000.f);
            CHECK(peak_rpm<=d.engine_max_rpm);
            CHECK(car.gear()>1);
        }
        const float speed=-car.velocity().z;
        CHECK(car.finite());
        CHECK(speed>25);
        CHECK(car.rotation()[1].y>.96f);
        car.input(0,0,1,0,0);
        for (int i=0;i<480;++i) car.step(kDt,floor);
        std::printf("[racecars] %s after 5 s %.1f km/h, after braking %.2f km/h\n",
                    spec.dir,speed*3.6f,glm::length(car.velocity())*3.6f);
        CHECK(glm::length(car.velocity())<2);
        CHECK(car.resets()==0);
    }
}

TEST_CASE("Heavy vehicle side panels buckle locally under a hard side strike", "[softpair][heavycrash]") {
    const auto striker=build("jeep");
    for (const auto& model:tuned_fleet()) {
        if (model.mass<4000) continue;
        CAPTURE(model.dir);
        std::vector<glm::vec3> body;
        const auto m=build(model.dir,0,&model,&body);
        REQUIRE(m.real);
        car_damage::State state;
        state.reset(car_damage::build_cage(body.data(),body.size(),m.lo,m.hi));
        Scene scene;
        cage_car::Car a,b;
        a.init(striker.p,glm::mat4(1));
        b.init(m.p,glm::rotate(glm::translate(glm::mat4(1),{0,0,-6.16f}),glm::radians(90.0f),glm::vec3(0,1,0)));
        for (int i=0;i<60;++i) { a.step(kDt,scene); b.step(kDt,scene); }
        a.start_motion({0,0,-22},0);
        b.start_motion({0,0,0},0);
        for (int i=0;i<180;++i) {
            const auto s=a.step_pair(kDt,scene,b,scene);
            if (s.contacts) car_damage::contact_mark(state,s.skin_b,glm::transpose(b.rotation())*s.normal,s.strongest,s.slip);
        }
        REQUIRE_FALSE(state.marks.empty());
        std::vector<glm::vec3> local;
        std::vector<float> rest;
        if (b.take_bent(local,rest)) {
            REQUIRE(local.size()==state.cage.pos.size());
            state.cage.pos=local;
            REQUIRE(rest.size()==state.cage.beams.size());
            for (size_t j=0;j<rest.size();++j) state.cage.beams[j].rest=rest[j];
            car_damage::shell_damage(state,m.p.d.wheel_pos,m.p.d.wheel_radius);
        }
        std::vector<car_damage::Frame> rf,nf;
        car_damage::frames(state.cage,true,rf); car_damage::frames(state.cage,false,nf);
        struct Vertex { glm::vec3 position,normal; glm::vec2 uv; };
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        REQUIRE(body.size()%3==0);
        for (auto v:body) {
            indices.push_back(uint32_t(vertices.size()));
            vertices.push_back({v,{-1,0,0},{0,0}});
        }
        car_damage::refine_panels(vertices,indices,m.lo.z,m.hi.z);
        float nearSide=0, farSide=0;
        for (const auto& vertex:vertices) {
            const auto v=vertex.position;
            if (std::abs(v.z)>2.0f || std::abs(v.x)<0.8f) continue;
            const auto bind=car_damage::bind_vertex(state.cage,rf,v);
            glm::vec3 pos,normal; float scratch;
            car_damage::deform(state,rf,nf,bind,v,{-1,0,0},pos,normal,scratch);
            REQUIRE(std::isfinite(pos.x+pos.y+pos.z));
            if (v.x<0) nearSide=std::max(nearSide,pos.x-v.x);
            else farSide=std::max(farSide,std::abs(pos.x-v.x));
        }
        std::printf("[heavy] %s mesh inward %.3f opposite %.3f marks %zu\n",model.dir,nearSide,farSide,state.marks.size());
        CHECK(nearSide>0.025f);
        CHECK(nearSide>farSide);
        CHECK(nearSide<0.35f);
    }
}

TEST_CASE("Settled wrecks sleep together and an incoming car or driver wakes the group", "[softpair][pileup]") {
    using Car=cage_car::Car;
    Scene scene;
    const auto model=build("jeep");
    Car cars[4];
    Car* group[]{&cars[0],&cars[1],&cars[2],&cars[3]};
    cage_car::World* worlds[]{&scene,&scene,&scene,&scene};
    const float length=model.hi.z-model.lo.z+0.03f;
    for (int i=0;i<4;++i)
        cars[i].init(model.p,glm::translate(glm::mat4(1),{0,0,(1-i)*length}));
    for (int i=0;i<420;++i) Car::step_group(kDt,group+1,worlds,3);
    for (int i=1;i<4;++i) REQUIRE(cars[i].asleep());
    const auto atRest=cars[2].com();
    for (int i=0;i<30;++i) Car::step_group(kDt,group+1,worlds,3);
    CHECK(glm::distance(cars[2].com(),atRest)==0.0f);
    cars[2].input(0.7f,0,0,0,0.7f);
    Car::step_group(kDt,group+1,worlds,3);
    for (int i=1;i<4;++i) CHECK_FALSE(cars[i].asleep());
    cars[2].input(0,0,1,0,0);
    for (int i=0;i<480;++i) Car::step_group(kDt,group+1,worlds,3);
    for (int i=1;i<4;++i) REQUIRE(cars[i].asleep());
    cars[0].start_motion({0,0,-12},0);
    float transferred=0;
    for (int i=0;i<45;++i) transferred+=Car::step_group(kDt,group,worlds,4).edge[2][3].impulse;
    CHECK(transferred>100);
    CHECK_FALSE(cars[3].asleep());
}

TEST_CASE("Four car pileups transfer force down the queue once per step", "[softpair][pileup]") {
    using Car=cage_car::Car;
    struct Queue { const char* first; const char* last; float speed; };
    const Queue cases[]={{"suv","saloon",28},{"suv","truck",28},{"suv","bus",28},
                         {"truck","bus",22},{"bus","truck",18}};
    for (const auto& test:cases) {
        CAPTURE(test.first,test.last,test.speed);
        Scene scene;
        const Built model[]={build(test.first),build("saloon"),build("sportscar"),build(test.last)};
        Car cars[4];
        Car* group[]{&cars[0],&cars[1],&cars[2],&cars[3]};
        cage_car::World* worlds[]{&scene,&scene,&scene,&scene};
        float z=0;
        for (int i=0;i<4;++i) {
            REQUIRE(model[i].real);
            if (i) z+=model[i-1].lo.z-model[i].hi.z-0.35f;
            cars[i].init(model[i].p,glm::translate(glm::mat4(1),{0,0,z}));
            for (int t=0;t<60;++t) cars[i].step(kDt,scene);
        }
        cars[0].start_motion({0,0,-test.speed},0);
        const float initial=0.5f*model[0].p.d.mass*test.speed*test.speed;
        float impulse[3]{}, peak=0, depth=0, up=1, lastSpeed=0;
        int deepestEdge=-1,deepestTick=-1;
        for (int tick=0;tick<240;++tick) {
            const auto contacts=Car::step_group(kDt,group,worlds,4);
            float kinetic=0;
            for (int i=0;i<4;++i) {
                REQUIRE(cars[i].finite());
                const auto velocity=cars[i].velocity();
                kinetic+=0.5f*model[i].p.d.mass*glm::dot(velocity,velocity);
                up=std::min(up,cars[i].rotation()[1].y);
                if (i==3) continue;
                REQUIRE(cars[i].com().z>cars[i+1].com().z);
                impulse[i]+=contacts.edge[i][i+1].impulse;
                if (contacts.edge[i][i+1].penetration>std::max(0.09f,depth))
                    std::printf("[depth] tick %d %d->%d %.4f m\n",tick,i,i+1,contacts.edge[i][i+1].penetration);
                if (contacts.edge[i][i+1].penetration>depth) {
                    depth=contacts.edge[i][i+1].penetration;
                    deepestEdge=i;
                    deepestTick=tick;
                }
                for (int j=i+2;j<4;++j) REQUIRE(contacts.edge[i][j].contacts==0);
            }
            peak=std::max(peak,kinetic/initial);
            lastSpeed=std::max(lastSpeed,-cars[3].velocity().z);
        }
        std::printf("[pileup] %s -> %s impulse %.0f %.0f %.0f depth %.3f energy %.4f up %.3f last %.2f\n",
                    test.first,test.last,impulse[0],impulse[1],impulse[2],depth,peak,up,lastSpeed);
        for (const auto& car:cars) CHECK(car.resets()==0);
        for (float j:impulse) CHECK(j>1000);
        CHECK(peak<1.03f);
        CHECK(lastSpeed>0.25f);
        CAPTURE(deepestEdge,deepestTick);
        CHECK(depth<0.060f);
        CHECK(up>0.80f);
    }
}

TEST_CASE("Reload a torn end brace without loading the other springs", "[softpair]") {
    const auto model=build("jeep");
    cage_car::Car car;
    car.init(model.p,glm::mat4(1));
    REQUIRE(car.broken_braces()==0);
    std::vector<float> lengths(model.p.beams.size(),0);
    for (size_t i=0;i<lengths.size();++i) {
        const auto [a,b]=model.p.beams[i];
        if ((a<4 || b<4) && a/4!=b/4 && a%4!=b%4) {
            lengths[i]=1.32f*glm::distance(model.p.nodes[a],model.p.nodes[b]);
            break;
        }
    }
    car.set_shape(lengths,model.p.nodes);
    CHECK(car.broken_braces()==1);
    Scene scene;
    for (int i=0;i<90;++i) car.step(kDt,scene);
    CHECK(car.resets()==0);
    CHECK(glm::length(car.velocity())<.5f);
    std::fill(lengths.begin(),lengths.end(),0);
    car.set_shape(lengths,model.p.nodes);
    CHECK(car.broken_braces()==0);
}

TEST_CASE("Door latch and glazing respond to local strain only", "[softpair]") {
    using namespace car_damage;
    Cage c;
    c.stations=2;
    for (float z:{-1.f,1.f}) for (float y:{0.f,1.f}) for (float x:{-1.f,1.f})
        c.rest.push_back({x,y,z});
    c.pos=c.rest;
    c.beams.push_back({0,4,2.f,2.f});
    State s;
    s.reset(c);
    Pieces pc{};
    pc.has[kDoorL]=pc.whas[kWinDoorL]=true;
    pc.c[kDoorL]=pc.wc[kWinDoorL]={-1,.5f,0};
    pc.h[kDoorL]=pc.wh[kWinDoorL]={.05f,.5f,1};
    const std::vector<float> beam(1,0),ov(8,0);
    auto apply=[&] { return overload(s,pc,s.cage.pos,ov,kHpPerMetre,&beam); };
    for (auto& v:s.cage.pos) v.z+=.4f;
    CHECK(apply()==0);
    CHECK_FALSE(s.loose(kDoorL));
    CHECK(s.crack[kWinDoorL]==0);
    auto jam=s;
    for (int i:{4,6}) jam.cage.pos[i].z-=.19f;
    overload(jam,pc,jam.cage.pos,ov,kHpPerMetre,&beam);
    CHECK((jam.jammed&1)!=0);
    CHECK_FALSE(jam.loose(kDoorL));
    for (int i:{4,6}) s.cage.pos[i].z+=.22f;
    CHECK(apply()==0);
    CHECK(s.loose(kDoorL));
    CHECK((s.windows&(1u<<kWinDoorL))!=0);
    s.cage.pos[2].y+=.8f;
    CHECK((apply()&(1u<<kDoorL))!=0);
    CHECK(apply()==0);
}

TEST_CASE("A crushed gearbox uncouples every chassis and repair restores drive", "[drivebreak][crashparts][softpair]") {
    car_engine::RunningGear gear;
    gear.strain(0,0,0,.25f);
    CHECK(gear.transmission(0)==Catch::Approx(.5f).margin(.001f));
    gear.strain(0,0,0,.36f);
    gear.strain(0,0,0,0);
    CHECK(gear.power(.5f)==0);
    for (const auto& model:tuned_fleet()) {
        CAPTURE(model.dir);
        const auto m=build(model.dir,0,&model);
        REQUIRE(m.real);
        cage_car::Car car;
        Scene road;
        car.init(m.p,glm::mat4(1));
        PhysicsWorld::WheelFit fit[4]{};
        float grip[4]={1,1,1,1}, drag[4]{};
        for (int w=0;w<4;++w) fit[w].transmission=gear.transmission(w);
        car.set_surface(grip,drag,fit);
        car.input(1,0,0,0,1);
        for (int i=0;i<20;++i) car.step(kDt,road);
        CHECK(car.finite());
        CHECK(car.clutch()==0);
        CHECK(car.shaft_load()==0);
        CHECK(car.rpm()>m.p.d.engine_idle_rpm);
        car.set_surface(grip,drag,nullptr);
        for (int i=0;i<80 && car.shaft_load()==0;++i) car.step(kDt,road);
        CHECK(car.shaft_load()>0);
    }
}

TEST_CASE("A broken drive path releases only the affected differential", "[drivebreak][crashparts][softpair]") {
    auto load=[](float front,bool locked,int lost,bool prop) {
        auto m=build("jeep");
        m.p.d.front_drive=front;
        m.p.d.locked_diff=locked;
        Scene road;
        cage_car::Car car;
        car.init(m.p,glm::mat4(1));
        if (lost>=0) car.wheel_off(lost);
        car_engine::RunningGear gear;
        gear.strain(0,0,prop?.5f:0.f);
        PhysicsWorld::WheelFit fit[4]{};
        float grip[4]={1,1,1,1}, drag[4]{};
        for (int w=0;w<4;++w) fit[w].transmission=gear.transmission(w);
        car.set_surface(grip,drag,fit);
        car.input(1,0,0,0,1);
        car.step(kDt,road);
        return car.shaft_load();
    };
    const float full=load(1,false,-1,false);
    REQUIRE(full>0);
    CHECK(load(1,false,0,false)==0);
    CHECK(load(0,false,3,false)==0);
    CHECK(load(0,true,3,false)==Catch::Approx(full*.5f).margin(.01f));
    CHECK(load(0,true,-1,true)==0);
    CHECK(load(1,false,-1,true)==Catch::Approx(full).margin(.01f));
    CHECK(load(.4f,true,-1,true)==Catch::Approx(full*.4f).margin(.01f));
    CHECK(load(.4f,false,0,false)==Catch::Approx(full*.6f).margin(.01f));
}

TEST_CASE("A severed shaft coasts without engine drag and retains service brakes", "[drivebreak][crashparts][softpair]") {
    auto coast=[](float pedal,float brake) {
        Run r;
        r.init("jeep");
        r.car.start_motion({0,0,-12},0);
        r.car.input(.5f,0,0,0,.5f);
        r.settle(.10f);
        PhysicsWorld::WheelFit fit[4]{};
        float grip[4]={1,1,1,1},drag[4]{};
        for (auto& f:fit) f.transmission=0;
        r.car.set_surface(grip,drag,fit);
        r.car.input(pedal,0,brake,0,std::abs(pedal));
        r.settle(.45f);
        CHECK(r.car.finite());
        CHECK(r.car.shaft_load()==0);
        CHECK(r.car.clutch()==0);
        return -r.car.velocity().z;
    };
    const float rolling=coast(0,0);
    REQUIRE(rolling>9.f);
    CHECK(coast(1,0)==Catch::Approx(rolling).margin(.01f));
    CHECK(coast(-1,0)==Catch::Approx(rolling).margin(.01f));
    CHECK(coast(0,1)<rolling-1.f);
}

TEST_CASE("A folded front suspension can pull a joint with both wheels attached", "[drivebreak][crashparts][softpair]") {
    auto m=build("jeep");
    m.p.d.front_drive=1;
    m.p.d.locked_diff=false;
    Scene road;
    cage_car::Car car;
    car.init(m.p,glm::mat4(1));
    auto shell=m.p.nodes;
    std::vector<float> rest(m.p.beams.size(),0);
    for (size_t j=0;j<shell.size();j+=4)
        if (shell[j].z<0) shell[j].x+=1.3f*m.p.d.wheel_radius;
    car.set_shape(rest,shell);
    REQUIRE(car.arm_damage(0)>=.94f);
    CHECK(car.arm_damage(1)<.94f);
    car.input(1,0,0,0,1);
    car.step(kDt,road);
    CHECK(car.shaft_load()==0);
    CHECK(car.clutch()==0);
    CHECK(car.finite());
}

TEST_CASE("An unloaded crank spins up according to flywheel inertia", "[drivebreak][crashparts][softpair]") {
    auto rise=[](float inertia) {
        auto m=build("jeep");
        m.p.d.engine_inertia=inertia;
        Scene road;
        cage_car::Car car;
        car.init(m.p,glm::mat4(1));
        PhysicsWorld::WheelFit fit[4]{};
        float grip[4]={1,1,1,1},drag[4]{};
        for (auto& f:fit) f.transmission=0;
        car.set_surface(grip,drag,fit);
        car.input(1,0,0,0,1);
        for (int i=0;i<5;++i) car.step(kDt,road);
        const float peak=car.rpm();
        CHECK(peak<=m.p.d.engine_max_rpm);
        car.input(0,0,0,0,0);
        car.step(kDt,road);
        CHECK(car.rpm()<peak);
        CHECK(car.rpm()>m.p.d.engine_idle_rpm);
        return peak-m.p.d.engine_idle_rpm;
    };
    const float light=rise(.25f);
    CHECK(light>rise(1.f)*2);
}

TEST_CASE("Exposed suspension stays inside each fleet wheel well", "[wheelwell][crashparts][softpair]") {
    for (const auto& model:tuned_fleet()) {
        CAPTURE(model.dir);
        const auto m=build(model.dir,0,&model);
        REQUIRE(m.real);
        const auto& d=m.p.d;
        std::ifstream description(std::string("assets/")+model.dir+"/"+model.json);
        std::stringstream json;
        json<<description.rdbuf();
        const float width=json_num(json.str(),"wheel_width",d.wheel_width);
        for (float tyre:{d.wheel_width,width}) for (const auto& hub:d.wheel_pos) {
            const auto plain=car_inner::broken_corner(hub,d.wheel_radius,tyre,false);
            const auto driven=car_inner::broken_corner(hub,d.wheel_radius,tyre,true);
            REQUIRE(!plain.empty());
            REQUIRE(driven.idx.size()>plain.idx.size());
            REQUIRE(driven.p.size()==driven.n.size());
            bool valid=true;
            for (size_t i=0;i<driven.p.size();++i) {
                const auto p=driven.p[i];
                valid &= p.x*hub.x>0 && std::abs(p.x)<std::abs(hub.x) &&
                    glm::length(glm::vec2(p.y-hub.y,p.z-hub.z))<d.wheel_radius &&
                    std::abs(glm::length(driven.n[i])-1.f)<.001f;
            }
            for (size_t i=0;i<driven.idx.size();i+=3) {
                const auto a=driven.p.at(driven.idx[i]), b=driven.p.at(driven.idx[i+1]), c=driven.p.at(driven.idx[i+2]);
                valid &= glm::dot(glm::cross(b-a,c-a),driven.n[driven.idx[i]])>1e-10f;
            }
            CHECK(valid);
        }
    }
}

TEST_CASE("Driver inputs cross centre smoothly and steering follows the turn radius", "[response][softpair]") {
    using namespace car_response;
    CHECK(stick(.05f)==0);
    CHECK(stick(.051f)<.001f);
    CHECK(stick(1)==1);
    CHECK(stick(-.3f)==-stick(.3f));
    CHECK(hold(.9f,-1,.01f)==-.01f);
    CHECK(hold(.9f,0,.01f)==0);
    for (float v:{0.f,12.f,34.f}) {
        auto steer=[&](int hz) {
            float x=.12f;
            for (int i=0;i<hz/5;++i) x=rack(x,-1,v,0,1.f/hz);
            return x;
        };
        CHECK(steer(30)==Catch::Approx(steer(120)).margin(.001f));
        CHECK(steer(30)<0);
        CHECK(rack(0,.01f,v,0,.04f)==.01f);
    }
    CHECK(rack(0,1,18,.3f,.02f)>rack(0,1,18,0,.02f));
    for (const auto& model:tuned_fleet()) {
        CAPTURE(model.dir);
        const auto m=build(model.dir,0,&model);
        const auto& d=m.p.d;
        const float x=std::abs(d.wheel_pos[0].x);
        const float in=front_angle(.45f,-x,m.wheelbase,2);
        const float out=front_angle(.45f,x,m.wheelbase,2);
        CHECK(in>.45f);
        CHECK(out<.45f);
        CHECK(in==-front_angle(-.45f,x,m.wheelbase,2));
        CHECK(front_angle(.45f,x,m.wheelbase,25)==.45f);
    }
}

TEST_CASE("Normal contact loses energy and bumper recovery fades with speed", "[response][softpair]") {
    using namespace car_response;
    for (float v:{.01f,.3f,1.f,2.f,4.f,10.f,25.f,55.f})
        for (float depth:{0.f,.005f,.017f,.04f,.10f})
            for (float slip:{0.f,1.f,10.f}) {
                const float f=contact_response(.4f,v,depth,.037f,slip,false,false);
                CHECK(std::abs(v-f*v)<=v);
                if (v>=10 || depth==0) CHECK(f==.4f);
                CHECK(contact_response(.4f,v,depth,.037f,slip,true,false)==.4f);
            }
    CHECK(contact_response(.4f,2,.017f,.037f,0,false,false)>1);
    CHECK(contact_response(.4f,2,.017f,.037f,0,false,true)<contact_response(.4f,2,.017f,.037f,0,false,false));
    CHECK(friction(12,.001f,false)<friction(1,.001f,false));
    CHECK(friction(12,.04f,false)>friction(12,.001f,false));
}

TEST_CASE("Parked cars yield on bumper taps and on hard rear impacts", "[response][softpair]") {
    auto m=build("jeep");
    for (float speed:{2.f,6.f,18.f,34.f}) {
        CAPTURE(speed);
        Scene scene;
        cage_car::Car a,b;
        a.init(m.p,glm::mat4(1));
        b.init(m.p,glm::translate(glm::mat4(1),{0,0,m.lo.z-m.hi.z-.16f}));
        for (int i=0;i<60;++i) { a.step(kDt,scene); b.step(kDt,scene); }
        a.start_motion({0,0,-speed},0);
        float impulse=0,peak=0,depth=0,travel=0,release=0;
        for (int i=0;i<120;++i) {
            const auto stats=a.step_pair(kDt,scene,b,scene);
            impulse+=stats.impulse;
            depth=std::max(depth,stats.penetration);
            peak=std::max(peak,glm::length(a.velocity())+glm::length(b.velocity()));
            travel=std::max(travel,-b.velocity().z);
            release=std::max(release,a.velocity().z-b.velocity().z);
            REQUIRE(a.finite());
            REQUIRE(b.finite());
        }
        std::printf("[bumper] %.1f transfer %.3f release %.3f depth %.4f peak %.3f\n",speed,travel,release,depth,peak);
        CHECK(impulse>0);
        CHECK(travel>.15f*speed);
        CHECK(depth<.09f);
        CHECK(peak<speed*1.25f);
        CHECK(release<speed*.65f);
    }
}

TEST_CASE("A broken latch allows closing and directional airflow only loads an open bonnet", "[panelmotion][softpair]") {
    using namespace car_flap;
    const Swing closed{-.45f,0}, closing{-.1f,0}, opening{.1f,0};
    for (float base:{-.30f,.30f}) {
        CHECK(angle(closed,base,.8f)==0);
        CHECK(std::abs(angle(closing,base,.8f))<.24f);
        CHECK(std::abs(angle(opening,base,.8f))>.24f);
        CHECK(angle(opening,base,.8f)==-angle(opening,-base,.8f));
    }
    CHECK(bonnet_wear(-50,.5f)==0);
    CHECK(bonnet_wear(50,0)==0);
    CHECK(bonnet_wear(50,.5f)>bonnet_wear(30,.5f));
    CHECK(bonnet_lift(50,.4f)>bonnet_lift(50,.1f));
    auto test=[](int hz) {
        Swing s;
        float hp=.35f;
        for (int i=0;i<6*hz && hp>0;++i) {
            const float a=angle(s,.30f,1-2*hp);
            step(s,bonnet_lift(38,a),1-2*hp,1.f/hz);
            hp-=bonnet_wear(38,a)/hz;
            if (hp<=0) return float(i+1)/hz;
        }
        return 0.f;
    };
    REQUIRE(test(60)>0.f);
    CHECK(std::abs(test(30)-test(120))<.1f);
}

TEST_CASE("A swinging panel passes its hinge velocity into release in vehicle coordinates", "[panelmotion][softpair]") {
    car_damage::PanelAttachment mount;
    const glm::vec3 centre(0,0,-1);
    const auto at=[](float a){return glm::rotate(glm::mat4(1),a,glm::vec3(1,0,0));};
    mount.follow(at(.2f),centre,.01f);
    CHECK(glm::length(mount.spin)==0);
    mount.follow(at(.22f),centre,.01f);
    CHECK(mount.spin.x==Catch::Approx(2.f).margin(.001f));
    CHECK(mount.velocity.y==Catch::Approx(2.f*std::cos(.21f)).margin(.001f));
    mount.follow(at(.20f),centre,.01f);
    CHECK(mount.spin.x<0);
    CHECK(mount.velocity.y<0);
    mount.follow(at(1.2f),centre,.002f);
    CHECK(glm::length(mount.velocity)<4.01f);
    CHECK(glm::length(mount.spin)<6.01f);
    mount.follow(at(0),centre,1.f);
    CHECK(glm::length(mount.velocity)==0);
    CHECK(glm::length(mount.spin)==0);
    mount={};
    CHECK_FALSE(mount.valid);
    const glm::vec3 out(.15f,0,0);
    CHECK(glm::length(car_damage::remaining_clearance(out,out*2.f))==0);
    CHECK(glm::distance(car_damage::remaining_clearance(out,-out),out)==0);
    CHECK(car_damage::remaining_clearance(out,{.06f,0,1}).x==Catch::Approx(.09f));
    CHECK(glm::distance(glm::vec3(mount.pose*glm::vec4(centre,1)),centre)==0);
}

TEST_CASE("Detached panels carry local chassis motion and bounded spin", "[panelmotion][crashparts][softpair]") {
    using namespace car_damage;
    const glm::vec3 half(.8f,.06f,.65f),centre(0,.8f,-1.4f),com(0,.55f,0);
    const glm::vec3 v(0,0,-18),omega(0,2,0);
    const glm::mat3 frame(1.f);
    const auto rest=release_panel(kBonnet,centre,half,frame,com,v,omega,0,{});
    CHECK(glm::length(rest.velocity-v-glm::cross(omega,centre-com))<.001f);
    CHECK(glm::distance(rest.spin,omega)<.001f);
    CHECK(rest.clearance.y>0);
    CHECK(rest.mass==panel_mass(kBonnet,{.8f,.22f,.65f}));
    for (int p=1;p<kPieces;++p) {
        const auto m=panel_mass(p,half);
        CHECK(m>0);
        CHECK(m<65);
    }
    auto hit=[&](float x,float closing) {
        Mark mark;
        mark.p=centre+glm::vec3(x,0,0);
        mark.dent=.25f;
        mark.dir={0,-1,0};
        return release_panel(kBonnet,centre,half,frame,com,v,omega,closing,{mark});
    };
    const auto left=hit(-.7f,70),right=hit(.7f,70);
    CHECK(left.spin.z<0);
    CHECK(right.spin.z>0);
    CHECK(left.spin.z==-right.spin.z);
    CHECK(glm::distance(left.velocity,right.velocity)<.001f);
    CHECK(glm::distance(left.velocity,rest.velocity)<5.f);
    CHECK(glm::distance(left.spin,omega)<=18.01f);
    CHECK(hit(0,20).velocity.y>hit(0,4).velocity.y);
    CHECK(glm::distance(hit(0,120).velocity,hit(0,50).velocity)<.001f);
}

TEST_CASE("A fast detached panel is stopped by a thin wall", "[panelmotion][crashparts][softpair]") {
    PhysicsWorld world;
    const PhysicsWorld::StaticBox wall{{0,2,0},{4,3,.04f}};
    world.static_set_group(PhysicsWorld::kStaticWorld,&wall,1);
    const PhysicsWorld::StreamPlace nearWall{{0,2,0},512.f,96.f};
    world.static_stream(&nearWall,1);
    REQUIRE(world.body_count()==1);
    const PhysicsWorld::StaticBox panel{{0,0,0},{.75f,.5f,.03f}};
    const auto id=world.add_debris_compound(&panel,1,{0,2,1.05f},glm::quat(1,0,0,0),
        car_damage::panel_mass(car_damage::kDoorL,panel.half_extents),{0,0,-90},{0,0,3});
    REQUIRE(id!=0);
    glm::mat4 pose(1);
    for (int i=0;i<5;++i) {
        world.step(1.f/60.f);
        REQUIRE(world.get_body_world_matrix(id,pose));
        CHECK(pose[3].z>0);
    }
    CHECK(pose[3].z<1.f);
    world.remove_body(id);
}

TEST_CASE("Gravel pickup is per wheel and sheds with rolling distance", "[fleetnext][stint]") {
    const auto model=build("comet27");
    Scene road;
    cage_car::Car car;
    car.init(model.p,glm::mat4(1));
    car.start_motion({0,0,-23},0);
    PhysicsWorld::WheelFit fit[4]{};
    float grip[4]={1,1,1,1},drag[4]{};
    fit[0].loose=fit[2].loose=1;
    car.set_surface(grip,drag,fit);
    for (int i=0;i<60;++i) car.step(kDt,road);
    const float caught=car.corner(0).surface.dirt;
    CHECK(caught>.7f);
    CHECK(car.corner(1).surface.dirt==0);
    car.set_surface(grip,drag);
    for (int i=0;i<60;++i) car.step(kDt,road);
    CHECK(car.corner(0).surface.dirt<caught);
    CHECK(car.corner(0).surface.dirt>.1f);
    car.tyre_service();
    CHECK(car.corner(0).surface.dirt==0);
}

TEST_CASE("A water film develops under load and drains progressively at the exit", "[fleetnext][stint]") {
    cage_car::TreadSurface tread;
    const float first=tread.step(.01f,0,1,40,40,0,1,.16f);
    for (int i=0;i<30;++i) tread.step(.01f,0,1,40,40,0,1,.16f);
    const float soaked=tread.step(.01f,0,1,40,40,0,1,.16f);
    CHECK(first>soaked);
    CHECK(soaked<.2f);
    CHECK(tread.step(.01f,0,0,40,40,0,1,1)<.5f);
    for (int i=0;i<60;++i) tread.step(.01f,0,0,40,40,0,1,1);
    CHECK(tread.lift<.01f);
    CHECK(cage_car::drift_assist(-.2f,20,22,.95f,1)>.95f);
    cage_car::Upright attached,hanging;
    WheelHistory damage;
    damage.lower=1;
    for (int i=0;i<100;++i) {
        attached.step(.006f,-.1f,1,.35f,20,{});
        hanging.step(.006f,-.1f,1,.35f,20,damage);
    }
    CHECK(attached.drop==0);
    CHECK(hanging.drop>.1f);
    CHECK(hanging.swing>.3f);
    hanging.step(.006f,.1f,1,.35f,20,damage);
    CHECK(hanging.drop==0);
}

TEST_CASE("Gearbox separation interrupts torque while a starved bearing seizes the motor", "[fleetnext][crashparts]") {
    car_engine::RunningGear gear;
    gear.cradle(.26f,0,0);
    CHECK(gear.motor_power()>0);
    CHECK(gear.transmission(0)==0);
    CHECK(gear.transmission(3)==0);
    gear.cradle(0,0,0);
    CHECK(gear.transmission(0)==0);
    gear={};
    gear.oil=.08f;
    gear.step(10,true,1,12);
    CHECK(gear.bearing==1);
    gear.oil=1;
    gear.step(90,false,0,0);
    CHECK(gear.motor_power()==0);
    for (const char* id:{"apex8","comet27"}) {
        const auto m=build(id);
        auto shape=m.p.nodes;
        const size_t box=m.p.d.rear_engine ? shape.size()-12:8;
        for (size_t j=0;j<4;++j) shape[box+j].x+=.32f;
        cage_car::Car car;
        car.init(m.p,glm::mat4(1));
        std::vector<float> rest(m.p.beams.size(),0);
        car.set_shape(rest,shape);
        CHECK(car.gearbox_slack()>.05f);
        CHECK(car.coupling_loss()==1);
        car.set_shape(rest,m.p.nodes);
        CHECK(car.coupling_loss()==0);
    }
}

TEST_CASE("A broken mount lets the engine move inside the damaged bay", "[softpair][crashparts]") {
    const auto model=build("jeep");
    auto shape=model.p.nodes;
    std::vector<float> rest(model.p.beams.size(),0);
    cage_car::Car car;
    car.init(model.p,glm::mat4(1));
    REQUIRE(car.engine_slack()==0);
    for (size_t j=0;j<shape.size();j+=4)
        if (shape[j].z<0) shape[j].z+=.36f;
    shape[4].x+=.38f;
    car.set_shape(rest,shape);
    CHECK(car.arm_damage(0)>.65f);
    CHECK(car.arm_damage(3)==0);
    REQUIRE(car.engine_slack()>.05f);
    Scene road;
    float travel=0;
    for (int i=0;i<80;++i) {
        car.step(kDt,road);
        travel=std::max(travel,car.engine_travel());
        REQUIRE(car.finite());
    }
    CHECK(travel>.001f);
    CHECK(travel<=car.engine_slack()+.01f);
    car.set_shape(rest,model.p.nodes);
    CHECK(car.engine_slack()==0);
    CHECK(car.arm_damage(0)==0);
}

TEST_CASE("Contact work crosses panel boundaries continuously and survives split impulses", "[railbend][crashparts]") {
    const auto m=build("saloon");
    const auto& nodes=m.p.nodes;
    const auto centre=.25f*(nodes[0]+nodes[1]+nodes[2]+nodes[3]);
    const auto front=glm::vec3(0,0,1);
    const auto patch=car_lattice::footprint(nodes,centre,front);
    REQUIRE(patch.n==4);
    car_lattice::Lattice sheet,split;
    sheet.init(nodes,m.p.d.mass,m.p.d.structure);
    split.init(nodes,m.p.d.mass,m.p.d.structure);
    sheet.strike(patch,1250);
    for (int i=0;i<100;++i) split.strike(patch,12.5f);
    for (int i=0;i<patch.n;++i) {
        CHECK(patch.weight[i]==Catch::Approx(.25f).margin(.001));
        CHECK(sheet.depth(patch.id[i])==Catch::Approx(split.depth(patch.id[i])).margin(1.e-5));
    }
    const auto saved=sheet.record();
    REQUIRE(car_lattice::valid(saved));
    car_lattice::PanelField field(nodes,saved);
    CHECK(field.displacement(centre).z==Catch::Approx(sheet.depth(patch)).margin(.001));
    CHECK(glm::length(field.displacement(nodes[28]))==0);
    const auto left=centre-glm::vec3(.0001f,0,0),right=centre+glm::vec3(.0001f,0,0);
    CHECK(glm::distance(field.displacement(left),field.displacement(right))<.0001f);
    const auto edge=car_lattice::footprint(nodes,nodes[0],{1,1,1});
    float sum=0;
    for (int i=0;i<edge.n;++i) {
        CHECK(edge.id[i]<car_lattice::count);
        sum+=edge.weight[i];
    }
    CHECK(sum==Catch::Approx(1));
    const auto door=car_lattice::footprint(nodes,nodes[12],{1,0,1});
    REQUIRE(door.n>0);
    for (int i=0;i<door.n;++i) CHECK(door.id[i]<128);
    CHECK(sheet.depth(car_lattice::footprint(nodes,centre,-front))==0);
}

TEST_CASE("Replay compression measures the actual bent section even on a rolled car", "[carreview][tilted]") {
    std::vector<glm::vec3> rest;
    for (int i=0;i<8;++i) for (int j=0;j<4;++j)
        rest.push_back({j%2 ? 1.f:-1.f,j>=2 ? 1.5f:.25f,i*.8f-2.f});
    const auto layout=car_structure::layout("saloon");
    const auto body=glm::rotate(glm::translate(glm::mat4(1),{1750,4,-357}),1.74f,
                                glm::normalize(glm::vec3(1,.5f,-.5f)));
    auto physical=rest;
    for (auto& v:physical) v=body*glm::vec4(v,1);
    car_measure::Snapshot s;
    s.read(rest,physical,layout,body);
    REQUIRE(s.available);
    CHECK(s.crush.cabin<.001f);
    CHECK(s.crush.front<.001f);
    CHECK(s.crush.rear<.001f);
    physical[0]+=glm::vec3(body[2])*.23f;
    physical[14]-=glm::vec3(body[1])*.08f;
    physical[31]-=glm::vec3(body[2])*.14f;
    s.read(rest,physical,layout,body);
    CHECK(s.crush.cabin==Catch::Approx(.08f).margin(.001));
    CHECK(s.crush.front==Catch::Approx(.23f).margin(.001));
    CHECK(s.crush.rear==Catch::Approx(.14f).margin(.001));
    CHECK(s.floor[0].x==Catch::Approx(-1.77f).margin(.001));
    physical.clear();
    s.read(rest,physical,layout,body);
    CHECK_FALSE(s.available);
}

TEST_CASE("The replay remembers wheel attitude and faults from that frame", "[carreview][drivex]") {
    const auto body=glm::rotate(glm::translate(glm::mat4(1),{200,-47,500}),1.97f,glm::normalize(glm::vec3(1,.2f,.5f)));
    const auto hub=glm::rotate(glm::translate(body,{-1.f,.4f,-1.7f}),.27f,glm::vec3(0,1,0));
    WheelHistory h;
    h.pressure=.8f;
    car_measure::Hub sample;
    for (float roll:{0.f,.7f,2.7f,4.1f}) {
        sample.read(body,glm::rotate(hub,roll,glm::vec3(1,0,0)),.064f,true,h,.42f,false,false);
        CHECK(sample.centre.x==Catch::Approx(-1.7).margin(.0001));
        CHECK(sample.centre.y==Catch::Approx(-1).margin(.0001));
        CHECK(sample.angle==Catch::Approx(.27).margin(.0001));
        CHECK(sample.psi==Catch::Approx(24));
        CHECK(sample.contact);
        CHECK(sample.fault==car_measure::Hub::Bent);
    }
    const auto saved=sample;
    h.failures=WheelHistory::burst;
    sample.read(body,hub,0,false,h,.42f,false,false);
    CHECK(sample.fault==car_measure::Hub::Flat);
    sample.read(body,hub,0,true,h,.42f,false,true);
    CHECK(sample.fault==car_measure::Hub::Missing);
    CHECK_FALSE(sample.contact);
    CHECK(saved.fault==car_measure::Hub::Bent);
    CHECK(saved.contact);
}

TEST_CASE("Crossed rails find the deepest edge between body samples", "[softpair][tilted]") {
    car_edge::ProjectedEdges a,b;
    a.edge[0]={0,1,{-1,0,.03f},{2,0,0}};
    a.count=1;
    b.edge[0]={1,2,{0,-1,.014f},{0,2,0}};
    b.edge[1]={2,3,{.5f,-1,.04f},{0,4,0}};
    b.edge[2]={3,4,{2,-1,.3f},{0,2,0}};
    b.edge[3]={4,5,{0,.2f,.3f},{1,0,0}};
    b.count=4;
    float depth=0,ta=0,tb=0;
    a.deepest(b,0,[&](auto&,auto&,float u,float v,auto p,auto q) {
        depth=p.z+q.z; ta=u; tb=v;
    });
    CHECK(depth==Catch::Approx(.07f));
    CHECK(ta==Catch::Approx(.75f));
    CHECK(tb==Catch::Approx(.25f));
}

TEST_CASE("A buckled rim uses one rolling lever for the tyre, damper and remote wheel", "[drivex][runout]") {
    using cage_car::Runout;
    constexpr float step=.0005f,radius=.34f;
    const glm::vec3 hub(-.54f,0,0);
    const float rim=Runout::from_bend(hub);
    REQUIRE(rim>.3f);
    PhysVehicleState remote{};
    remote.body=glm::mat4(1);
    const glm::vec3 centre(-.7f,radius,-1.f);
    float work=0;
    for (int i=0;i<80;++i) {
        const float roll=6.2831853f*i/80;
        const auto r=Runout::sample(roll,radius,rim);
        const float slope=(Runout::sample(roll-step,radius,rim).loss-
                           Runout::sample(roll+step,radius,rim).loss)/(2*step);
        CHECK(r.arm==Catch::Approx(slope).margin(4e-6));
        CHECK(r.loss>=0);
        CHECK(r.loss<.02f);
        work+=r.arm*4000.f;
        place_remote_hub(remote,0,centre,radius,glm::vec3(0),false,roll,{},hub);
        const auto axle=glm::vec3(remote.wheel[0][0]);
        CHECK(axle.z==Catch::Approx(-r.toe).margin(.00004));
        CHECK(axle.y==Catch::Approx(-r.camber).margin(.00004));
        CHECK(glm::vec3(remote.wheel[0][3])==centre);
    }
    CHECK(std::abs(work)<.001f);
    place_remote_hub(remote,0,centre,radius,glm::vec3(0),false,1.f);
    CHECK(glm::vec3(remote.wheel[0][0])==glm::vec3(1,0,0));
}

TEST_CASE("A damaged axle rebounds and regains steady support across the fleet", "[damagedride][strut]") {
    const float grip[]{1,1,1,1},drag[4]{};
    for (const auto& model:tuned_fleet()) {
        CAPTURE(model.dir);
        auto m=build(model.dir,1,&model);
        REQUIRE(m.real);
        auto& d=m.p.d;
        const std::string name=model.dir;
        if (name=="apex8" || name=="comet27") northbank::race_tune(d,name=="apex8");
        d.suspension_travel_up=npc::car_handling(model.dir)->travel_up*d.wheel_radius;
        d.gravity=14.2f;
        d.bump_stop=1.f;
        for (int damaged:{2,4}) {
            CAPTURE(damaged);
            Scene road;
            cage_car::Car car;
            car.init(m.p,glm::mat4(1));
            PhysicsWorld::WheelFit fit[4]{};
            for (int w=0;w<damaged;++w) fit[w].history.strut=1.f;
            car.set_surface(grip,drag,fit);
            for (int i=0;i<60;++i) car.step(kDt,road);
            // Give the springs one compressive stroke on level ground.
            // Keep rolling for the axle case so sleep cannot mask a hop.
            car.start_motion({0,-1.7f,damaged==2 ? -17.f:0.f},0);
            float peak=0,late=0,low=1e9f,high=-1e9f;
            int lifted=0;
            for (int i=0;i<420;++i) {
                car.step(kDt,road);
                if (i<120) peak=std::max(peak,car.velocity().y);
                if (i<270) continue;
                late=std::max(late,std::abs(car.velocity().y));
                const float y=car.pose()[3].y;
                high=std::max(high,y);
                low=std::min(low,y);
                for (int w=0;w<4;++w) if (!car.wheel(w).contact) ++lifted;
            }
            CAPTURE(peak,late,high,low,lifted);
            REQUIRE(car.finite());
            CHECK(car.resets()==0);
            CHECK(car.corner(0).strut==1.f);
            CHECK(peak>.1f);
            CHECK(late<.1f);
            CHECK(high-low<.012f);
            CHECK(lifted==0);
            std::printf("[ridecheck] %s f%d peak%.3f vy%.3f dy%.4f air%d\n",model.dir,damaged,peak,late,high-low,lifted);
        }
    }
}

TEST_CASE("Pavement works the springs without unloading a tyre on a straight","[pavement]") {
    const bool circuit=GENERATE(false,true);
    const Kind spec=circuit ? Kind{"apex8","car.json",825.f}:Kind{"estate","car.json",1700.f};
    auto model=build(spec.dir,1,&spec);
    REQUIRE(model.real);
    if (circuit) northbank::race_tune(model.p.d,true);
    NorthbankStrip road;
    road.width=circuit ? .98f:1.f;
    for (float speed:{circuit ? 48.f:22.f,circuit ? 80.f:53.f}) {
        cage_car::Car car;
        car.init(model.p,glm::mat4(1.f));
        if (circuit) {
            TrackSetup setup; setup.active=true;
            car.track_setup(setup,0);
        }
        for (int i=0;i<120;++i) car.step(kDt,road);
        car.start_motion({0,0,-speed},0);
        float low=1.f,high=0.f,peak=0.f,split=0.f;
        int missed=0;
        for (int i=0;i<720;++i) {
            car.step(kDt,road);
            if (i<120) continue; // ignore the initial pitch under load
            for (int w=0;w<4;++w) if (!car.wheel(w).contact) ++missed;
            float left=car.wheel(0).len,right=car.wheel(1).len;
            low=std::min(low,left);
            high=std::max(high,left);
            split=std::max(split,std::abs(left-right));
            peak=std::max(peak,std::abs(car.velocity().y));
        }
        CAPTURE(spec.dir,speed,low,high,split,peak,missed);
        CHECK(car.finite());
        CHECK(car.resets()==0);
        CHECK(missed==0);
        CHECK(high-low>.004f);
        CHECK(high-low<.065f);
        CHECK(split>.001f);
        CHECK(peak<.5f);
        std::printf("[pavement] %s %.0f m/s, spring stroke %.1f mm, side difference %.1f mm, peak vertical speed %.3f m/s, misses %d\n",
                    spec.dir,speed,1000.f*(high-low),1000.f*split,peak,missed);
    }
}

TEST_CASE("A damaged Apex 8 settles after leaving the Northbank rumble strip", "[damagedride][racekerb]") {
    const Kind spec{"apex8","car.json",825.f};
    auto m=build(spec.dir,1,&spec);
    REQUIRE(m.real);
    auto& d=m.p.d;
    northbank::race_tune(d,true);
    d.suspension_travel_up=npc::car_handling(spec.dir)->travel_up*d.wheel_radius;
    d.gravity=14.2f;
    d.bump_stop=1.f;
    NorthbankStrip road;
    for (float speed:{28.f,58.f}) {
        CAPTURE(speed);
        cage_car::Car car;
        // Start on the last 28 m of the strip. The next kerb is on
        // a different bend, so continue on a flat road after the exit.
        car.init(m.p,glm::translate(glm::mat4(1),{-4.93f,.06f,-164.f}));
        TrackSetup setup; setup.active=true;
        car.track_setup(setup,0);
        PhysicsWorld::WheelFit fit[4]{};
        fit[0].history.strut=.94f;
        fit[1].history.strut=.88f;
        fit[0].hub_bend={.12f,.29f,.19f};
        const float grip[]{1,1,1,1},drag[4]{};
        car.set_surface(grip,drag,fit);
        for (int i=0;i<100;++i) car.step(kDt,road);
        car.start_motion({0,0,-speed},0);
        int raised=0,air=0;
        float late=0,low=1e9f,high=-1e9f;
        Scene flat;
        for (int i=0;i<420;++i) {
            if (car.pose()[3].z>-200.f) {
                car.step(kDt,road);
                if (road.height(glm::vec3(car.wheel(0).xf[3]))>.03f) ++raised;
                continue;
            }
            car.step(kDt,flat);
            if (i<300) continue;
            late=std::max(late,std::abs(car.velocity().y));
            low=std::min(low,car.pose()[3].y);
            high=std::max(high,car.pose()[3].y);
            for (int w=0;w<4;++w) if (!car.wheel(w).contact) ++air;
        }
        CAPTURE(raised,air,late,low,high);
        REQUIRE(raised>15);
        REQUIRE(high>=low);
        CHECK(car.finite());
        CHECK(car.resets()==0);
        CHECK(car.corner(0).strut>=.94f);
        CHECK(car.corner(0).rim>0.f);
        CHECK(air==0);
        CHECK(late<.1f);
        CHECK(high-low<.01f);
        std::printf("[kerbride] %.0f m/s: exit travel %.2f mm vertical speed %.3f m/s missed %d\n",speed,1000.f*(high-low),late,air);
    }
}

TEST_CASE("A dangling hub takes up slack without cycling between full extension and compression", "[damagedride][hubstrike]") {
    WheelHistory damage;
    damage.lower=1.f;
    for (float dt:{1.f/1440.f,1.f/720.f,1.f/240.f}) {
        cage_car::Upright hub;
        constexpr float radius=.33f;
        // A fixed chassis with a loose wheel just reaching the road.
        // Each millimetre of drop comes back as a shorter spring length.
        float low=1.f,high=0.f;
        for (float t=0;t<.5f;t+=dt) {
            hub.step(dt,-.015f+hub.drop,1,radius,14,damage);
            if (t<.3f) continue;
            low=std::min(low,hub.drop);
            high=std::max(high,hub.drop);
        }
        CAPTURE(dt,low,high);
        CHECK(low>.015f);
        CHECK(high-low<.0005f);
        hub.step(dt,.1f,1,radius,14,damage);
        CHECK(hub.drop==0.f);
    }
}

TEST_CASE("A damaged wheel pulses under its own corner across the fleet", "[drivex][runout]") {
    const float grip[]{1,1,1,1},drag[4]{};
    for (const auto& model:tuned_fleet()) {
        CAPTURE(model.dir);
        auto m=build(model.dir,1,&model);
        REQUIRE(m.real);
        Scene floor;
        cage_car::Car car;
        car.init(m.p,glm::mat4(1));
        PhysicsWorld::WheelFit fit[4]{};
        fit[0].hub_bend=glm::vec3(0,0,.49f);
        car.set_surface(grip,drag,fit);
        for (int i=0;i<60;++i) car.step(kDt,floor);
        car.start_motion({0,0,-16},0);
        float initial=car.energy(),low=1e9f,high=0,peak=0;
        // Project both corners onto the damaged rim's rotation. Remove
        // the static load so a partial last revolution cannot look like
        // a once-per-turn vibration.
        glm::vec2 phaseSum(0),harmonic[2]{glm::vec2(0),glm::vec2(0)};
        float loaded[2]{};
        int samples=0;
        for (int i=0;i<95;++i) {
            car.step(kDt,floor);
            REQUIRE(car.finite());
            const auto& w=car.wheel(0);
            peak=std::max(peak,car.energy()/initial);
            if (i<20) continue;
            low=std::min(low,w.load);
            high=std::max(high,w.load);
            const glm::vec2 phase(std::cos(w.roll),std::sin(w.roll));
            phaseSum+=phase;
            ++samples;
            for (int j=0;j<2;++j) {
                const float f=car.wheel(j).load;
                harmonic[j]+=phase*f;
                loaded[j]+=f;
            }
        }
        REQUIRE(loaded[0]>0);
        REQUIRE(loaded[1]>0);
        auto pulse=[&](int side) {
            return 2.f*glm::length(harmonic[side]/loaded[side]-phaseSum/float(samples));
        };
        std::printf("[runout] %s load %.0f %.0f N energy %.4f pulse %.4f opposite %.4f\n",
                    model.dir,low,high,peak,pulse(0),pulse(1));
        CHECK(pulse(0)>.02f);
        CHECK(pulse(0)>pulse(1));
        CHECK(car.corner(0).rim>.4f);
        CHECK(car.corner(1).rim==0);
        CHECK(peak<1.01f);
        CHECK(high-low>.02f*(high+low));
        CHECK(car.energy()<initial);
        CHECK(car.resets()==0);
    }
}

TEST_CASE("A pushed-in arch rubs its own tyre before the rails bend across the fleet", "[railbend][arch]") {
    const auto fleet=tuned_fleet();
    REQUIRE(fleet.size()==std::size(car_structure::fleet));
    for (const auto& model:fleet) {
        const auto m=build(model.dir,1,&model);
        REQUIRE(m.real);
        const auto& d=m.p.d;
        const auto& rest=m.cage.rest;
        for (int w=0;w<4;++w) {
            CAPTURE(model.dir,w);
            car_damage::State state;
            state.reset(m.cage);
            const auto hub=d.wheel_pos[w];
            const auto crown=hub+glm::vec3(0,.92f*d.wheel_radius,0);
            const auto patch=car_lattice::footprint(rest,crown,{w%2 ? -1.f:1.f,0,0});
            car_lattice::Lattice sheet;
            sheet.init(rest,d.mass,d.structure);
            sheet.strike(patch,12000);
            REQUIRE(state.panels(sheet.record()));
            CHECK(car_damage::max_displacement(state.cage)==0);
            CHECK(state.arch_contact(w,hub,d.wheel_radius)>.05f);
            CHECK(state.arch_contact(w^1,d.wheel_pos[w^1],d.wheel_radius)==0);
            CHECK(state.arch_contact(w^2,d.wheel_pos[w^2],d.wheel_radius)==0);
            if (w<2) {
                state.lost=uint16_t(1u<<(w ? car_damage::kWingR:car_damage::kWingL));
                CHECK(state.arch_contact(w,hub,d.wheel_radius)==0);
            }
        }
    }
}

TEST_CASE("Every fleet wheel arch can pinch one sidewall without detaching the hub", "[crashparts][softpair][arch]") {
    for (const auto& model:tuned_fleet()) {
        CAPTURE(model.dir);
        std::vector<glm::vec3> body;
        const auto m=build(model.dir,0,&model,&body);
        const auto& cage=m.cage;
        const auto& d=m.p.d;
        for (int w=0;w<4;++w) {
            CAPTURE(w);
            car_damage::State st;
            st.reset(cage);
            const int side=w%2;
            auto shift=[&](glm::vec3 delta) {
                for (size_t i=side;i<cage.rest.size();i+=4)
                    if ((cage.rest[i].z<0)==(w<2)) st.cage.pos[i]=cage.rest[i]+delta*d.wheel_radius;
                car_damage::shell_damage(st,d.wheel_pos,d.wheel_radius);
            };
            shift({0,.57f,0});
            CHECK(st.flat==0);
            CHECK(st.arch_contact(w,d.wheel_pos[w],d.wheel_radius)==0.f);
            shift({side ? .58f:-.58f,0,0});
            CHECK(st.flat==0);
            CHECK(st.arch_contact(w,d.wheel_pos[w],d.wheel_radius)==0.f);
            shift({side ? -.45f:.45f,0,0});
            CHECK(st.flat==0);
            CHECK(st.arch_contact(w,d.wheel_pos[w],d.wheel_radius)>.5f);
            CHECK(st.arch_contact(w^1,d.wheel_pos[w^1],d.wheel_radius)==0.f);
            if (w<2) {
                st.lost=uint16_t(1u<<(w ? car_damage::kWingR:car_damage::kWingL));
                CHECK(st.arch_contact(w,d.wheel_pos[w],d.wheel_radius)==0.f);
                st.lost=0;
            }
            shift({side ? -.58f:.58f,0,0});
            CHECK(st.flat==(1u<<w));
            CHECK(st.lost==0);
            shift({0,0,0});
            CHECK(st.flat==(1u<<w));
            st.reset(cage);
            CHECK(st.flat==0);
            shift({0,0,w<2 ? .72f:-.72f});
            CHECK(st.flat==(1u<<w));
        }
    }
}

TEST_CASE("A folded arch slows the car and heats only the rubbing shoulder across the fleet", "[arch][drivex]") {
    const float grip[]{1,1,1,1},drag[4]{};
    const auto fleet=tuned_fleet();
    REQUIRE(fleet.size()==std::size(car_structure::fleet));
    for (const auto& model:fleet) {
        CAPTURE(model.dir);
        const auto m=build(model.dir,1,&model);
        REQUIRE(m.real);
        Scene floor;
        car_damage::State state;
        state.reset(m.cage);
        const auto& d=m.p.d;
        for (size_t i=0;i<state.cage.rest.size();i+=4)
            if (state.cage.rest[i].z<0) state.cage.pos[i].x+=.48f*d.wheel_radius;
        const float rub=state.arch_contact(0,d.wheel_pos[0],d.wheel_radius);
        REQUIRE(rub>.7f);
        auto coast=[&](float contact) {
            cage_car::Car car;
            car.init(m.p,glm::mat4(1));
            PhysicsWorld::WheelFit fit[4]{};
            fit[0].arch_rub=contact;
            car.set_surface(grip,drag,fit);
            for (int i=0;i<45;++i) car.step(kDt,floor);
            car.start_motion({0,0,-18.f},0);
            for (int i=0;i<60;++i) car.step(kDt,floor);
            REQUIRE(car.finite());
            REQUIRE(car.resets()==0);
            if (contact>0) {
                const auto& tyre=car.corner(0);
                CHECK(tyre.wear>car.corner(1).wear+.002f);
                CHECK(tyre.band(2)>tyre.band(0));
                CHECK(tyre.disc==24.f);
            }
            return -car.velocity().z;
        };
        const float intact=coast(0),damaged=coast(rub);
        std::printf("[arch] %s coast %.3f -> %.3f m/s\n",model.dir,double(intact),double(damaged));
        CHECK(damaged<intact-.02f);
    }
}

TEST_CASE("Every suspension takes hard stop work only at the wheels that bottom out", "[car_landing][strut]") {
    // Drop onto wheel pads so the body cannot take some of the impact
    // before the long travel wheels reach their stops.
    struct Pads : Scene {
        void collide(const cage_car::Car&,std::vector<cage_car::Contact>&) override {}
    } pads;
    const auto fleet=tuned_fleet();
    REQUIRE(fleet.size()==std::size(car_structure::fleet));
    for (const auto& model:fleet) {
        CAPTURE(model.dir);
        auto m=build(model.dir,1,&model);
        REQUIRE(m.real);
        const std::string_view kind=model.dir;
        if (kind=="apex8" || kind=="comet27") northbank::race_tune(m.p.d,kind=="apex8");
        auto drop=[&](float down,bool missing) {
            cage_car::Car car;
            car.init(m.p,glm::translate(glm::mat4(1),{0,.55f,0}));
            if (missing) car.wheel_off(0);
            car.start_motion({0,-down,-15},0);
            for (int i=0;i<30;++i) car.step(kDt,pads);
            REQUIRE(car.finite());
            REQUIRE(car.resets()==0);
            WheelHistory h[4];
            car_lattice::Record dents{};
            car.read_history(h,dents);
            float worst=0;
            for (int i=0;i<4;++i) {
                REQUIRE(h[i].valid());
                worst=std::max(worst,h[i].strut);
            }
            if (missing) CHECK(h[0].strut==0.f);
            return worst;
        };
        CHECK(drop(5.f,false)==0);
        const float hard=drop(15.f,false),three=drop(15.f,true);
        std::printf("[strut] %s hard %.3f three %.3f\n",model.dir,double(hard),double(three));
        CHECK(hard>.05f);
        CHECK(three>.05f);
    }
}

TEST_CASE("Hot brakes carry less stopping force into the next drive across the fleet", "[stint][drivex]") {
    const float grip[]{1,1,1,1},drag[4]{};
    const auto fleet=tuned_fleet();
    REQUIRE(fleet.size()==std::size(car_structure::fleet));
    for (const auto& model:fleet) {
        CAPTURE(model.dir);
        const auto m=build(model.dir,1,&model);
        REQUIRE(m.real);
        Scene floor;
        auto stop=[&](float temp) {
            cage_car::Car car;
            car.init(m.p,glm::mat4(1));
            PhysicsWorld::WheelFit fit[4]{};
            for (auto& f:fit) f.history.disc=temp;
            car.set_surface(grip,drag,fit);
            for (int i=0;i<45;++i) car.step(kDt,floor);
            car.start_motion({0,0,-22},0);
            car.input(0,0,.4f,0,0);
            for (int i=0;i<60;++i) car.step(kDt,floor);
            PhysVehicleState state;
            car.read_motion(state);
            WheelHistory history[4];
            car_lattice::Record dents{};
            REQUIRE(car.read_history(history,dents));
            REQUIRE(car.finite());
            CHECK(car.resets()==0);
            CHECK(state.clutch==car.clutch());
            CHECK(state.shaft_load==car.shaft_load());
            for (int w=0;w<4;++w) {
                CHECK(history[w].valid());
                CHECK(history[w].disc==car.corner(w).disc);
                CHECK(state.rolling_scale[w]==car.rolling_scale(w));
            }
            CHECK(history[0].disc>24);
            return -state.velocity.z;
        };
        const float cold=stop(24),hot=stop(730);
        std::printf("[fade] %s after 0.5 s cold %.3f hot %.3f m/s\n",model.dir,double(cold),double(hot));
        CHECK(cold<hot);
        CHECK(hot<22.f);
    }
}

TEST_CASE("A puncture changes the resting hub height and rolling speed on either chassis", "[crashparts][softpair][arch]") {
    auto model=build("jeep");
    Scene road;
    cage_car::Car a,b;
    model.p.d.front_drive=.5f;
    model.p.d.locked_diff=false;
    a.init(model.p,glm::mat4(1));
    model.p.d.locked_diff=true;
    b.init(model.p,glm::translate(glm::mat4(1),{6.f,0,0}));
    for (int i=0;i<180;++i) { a.step(kDt,road); b.step(kDt,road); }
    const float grip[]{1,1,1,1},drag[]{0,0,0,0};
    PhysicsWorld::WheelFit fit[4]{};
    fit[0].flat=true;
    const auto before=a.wheel(0).xf[3].y;
    a.set_surface(grip,drag,fit);
    b.set_surface(grip,drag,fit);
    for (int i=0;i<120;++i) {
        const float was=a.rolling_scale(0);
        const auto stats=a.step_pair(kDt,road,b,road);
        REQUIRE(stats.contacts==0);
        CHECK(a.rolling_scale(0)<=was);
        CHECK(was-a.rolling_scale(0)<.015f);
        CHECK(a.rolling_scale(1)==1.f);
        CHECK(b.rolling_scale(0)==a.rolling_scale(0));
    }
    for (auto* car:{&a,&b}) {
        CHECK(car->rolling_scale(0)==.72f);
        CHECK(car->wheel(0).xf[3].y<before-.18f*model.p.d.wheel_radius);
        CHECK(std::abs(car->wheel(0).xf[3].y-car->rolling_radius(0))<.025f);
        car->start_motion({0,0,-12},0);
        car->step(kDt,road);
        if (car==&a) CHECK(std::abs(car->wheel(0).spin)>std::abs(car->wheel(1).spin));
        else CHECK(std::abs(car->wheel(0).spin-car->wheel(1).spin)<.001f);
        car->set_surface(grip,drag);
        for (int i=0;i<60;++i) car->step(kDt,road);
        CHECK(car->rolling_scale(0)==1.f);
        CHECK(car->finite());
    }
}

TEST_CASE("A compressed sidewall bottoms progressively without reversing the incoming speed", "[softpair][hubstrike]") {
    using car_response::tyre_impulse;
    for (float radius:{.27f,.41f,.59f}) {
        const auto press=[&](float depth,float span) {
            return tyre_impulse(.001f,depth,span,20.f,.01f,24000);
        };
        CHECK(press(.10f*radius,radius)==Catch::Approx(24));
        CHECK(press(.25f*radius,radius)>press(.10f*radius,radius));
        CHECK(press(.35f*radius,radius)>press(.25f*radius,radius));
        CHECK(press(.50f*radius,radius)==Catch::Approx(press(.35f*radius,radius)));
        CHECK(press(.25f*radius,2*radius)==Catch::Approx(24));
        CHECK(tyre_impulse(.002f,radius,radius,-10,.02f,24000)==0);
        CHECK(tyre_impulse(.002f,radius,radius,.1f,.02f,24000)<=5.f);
    }
}

TEST_CASE("Hub damage follows the work of one blow across substeps", "[softpair][hubstrike]") {
    const glm::vec3 axis(1,0,0);
    for (float load:{3300.f,26000.f}) for (float r:{.29f,.51f}) {
        cage_car::Corner c;
        for (int i=0;i<600;++i) {
            c.unload(kDt);
            c.strike(axis,load*r,1.9f,load,r);
            c.strike(axis,0,21,load,r);
        }
        CHECK(c.severity==0.f);
        float previous=0;
        for (int steps:{12,24,48,96}) {
            c={};
            for (int k=0;k<steps;++k) {
                c.unload(.024f/steps);
                c.strike(axis,1.6f*load*r/steps,18,load,r);
            }
            CAPTURE(steps,load,r,c.severity);
            REQUIRE(c.severity>.4f);
            CHECK(c.severity<.7f);
            if (previous>0) CHECK(std::abs(previous-c.severity)<.015f);
            previous=c.severity;
            for (int i=0;i<240;++i) c.unload(kDt);
            CHECK(c.pulse==glm::vec3(0));
            CHECK(c.bend.x==Catch::Approx(previous));
            CHECK(c.spring==0);
            CHECK(c.damper>0);
            CHECK(c.tie>0);
        }
        c.strike(axis,5*load*r,18,load,r);
        CHECK(c.rim==1);
        CHECK(c.tie==1);
        CHECK(c.brake>.6f);
    }
}

TEST_CASE("A kerb strains the struck side only on a fast sideways approach", "[car_hits][hubstrike]") {
    for (const char* model:{"saloon","jeep","van"}) {
        for (const auto speed:{3.f,10.f,18.f}) {
            Run r; r.init(model);
            r.world.step_x=.5f*r.B.track+.22f;
            r.world.step_h=.15f;
            r.throw_at({speed,0,0});
            for (int i=0;i<30 && !r.car.trips();++i) r.step();
            const auto& front=r.car.corner(1);
            const auto& rear=r.car.corner(3);
            CAPTURE(model,speed,r.car.trips(),front.severity,rear.severity);
            REQUIRE(r.car.trips()>0);
            CHECK(r.car.corner(0).severity==0);
            CHECK(r.car.corner(2).severity==0);
            if (speed<=3.f) {
                CHECK(front.severity==0);
                CHECK(rear.severity==0);
            } else {
                CHECK(std::min(front.bend.x,rear.bend.x)<-.05f);
                CHECK(std::max(front.severity,rear.severity)<=1.f);
                CHECK(r.car.finite());
            }
        }
        Run road; road.init(model);
        road.world.step_x=.5f*road.B.track+.22f;
        road.world.step_h=.025f;
        road.throw_at({18,0,0});
        for (int i=0;i<20;++i) road.step();
        for (int w=0;w<4;++w) CHECK(road.car.corner(w).severity==0);
    }
}

TEST_CASE("A second blow loads the remaining travel without counting each solver pass", "[softpair][hubstrike]") {
    const glm::vec3 axis(1,0,0);
    for (float load:{3300.f,26000.f}) for (float radius:{.29f,.51f}) {
        float previous=0;
        for (int steps:{12,24,48,96}) {
            auto hit=[&](cage_car::Corner& c,glm::vec3 direction) {
                for (int k=0;k<steps;++k) {
                    c.unload(.024f/steps);
                    c.strike(direction,1.6f*load*radius/steps,18,load,radius);
                    c.restore(c.bend);
                }
            };
            cage_car::Corner c;
            hit(c,axis);
            const auto one=c;
            REQUIRE(one.severity>.4f);
            for (int k=0;k<40;++k) {
                c.unload(.005f);
                c.strike(axis,load*radius,1.9f,load,radius);
            }
            CHECK(c.severity==one.severity);
            CHECK(c.remaining==0);
            auto opposing=c,crosswise=c;
            hit(c,axis);
            CAPTURE(steps,load,radius,one.severity,c.severity);
            CHECK(c.severity==Catch::Approx(one.severity*(2.f-one.severity)).margin(.00001f));
            CHECK(c.tie>one.tie);
            CHECK(c.rim>one.rim);
            CHECK(c.severity<1.f);
            if (previous>0) CHECK(std::abs(previous-c.severity)<.015f);
            previous=c.severity;
            hit(opposing,-axis);
            CHECK(opposing.bend.x>one.bend.x);
            hit(crosswise,{0,0,1});
            CHECK(crosswise.bend.z>.05f);
            CHECK(crosswise.severity>one.severity);
            CHECK(crosswise.bend.x>0);
            // A reloaded car should respond like the one which stayed active.
            cage_car::Corner loaded;
            loaded.restore(one.bend);
            hit(loaded,axis);
            CHECK(glm::distance(loaded.bend,c.bend)<.00001f);
            for (int k=0;k<20;++k) {
                c.unload(.16f);
                c.strike(axis,.25f*load*radius,18,load,radius);
            }
            CHECK(c.severity==previous);
        }
    }
}

TEST_CASE("Remote impact corrections stop carrying a car through the contact", "[softpair][hubstrike]") {
    for (float sign:{-1.f,1.f}) for (double gap:{33.,67.,100.}) {
        net::CarBuffer buffer;
        net::CarState pose{};
        pose.v[2]=sign*21.f;
        REQUIRE(buffer.add(1000,pose,1055));
        REQUIRE(buffer.present(1055,10).valid);
        // The second packet reports an abrupt stop followed by a rebound.
        // A sideways position discrepancy is unrelated to the impact.
        pose.p[0]=.12f;
        pose.p[2]=sign*.42f;
        pose.v[2]=-sign*2.f;
        REQUIRE(buffer.add(1000+gap,pose,1055+gap));
        const auto target=buffer.sample(1055+gap);
        auto shown=buffer.present(1055+gap,gap);
        REQUIRE(shown.valid);
        CHECK(std::abs(shown.s.p[2]-target.s.p[2])<.041f);
        CHECK(shown.s.p[0]>0.f);
        CHECK(shown.s.p[0]<.10f);
        CHECK(shown.s.v[2]==target.s.v[2]);
        shown=buffer.present(1065+gap,10);
        CHECK(std::abs(shown.s.p[2]-buffer.sample(1065+gap).s.p[2])<.041f);
    }
    // Ordinary braking retains the existing position filter.
    net::CarBuffer slow;
    net::CarState pose{};
    pose.v[2]=20.f;
    REQUIRE(slow.add(1000,pose,1055));
    REQUIRE(slow.present(1055,10).valid);
    pose.v[2]=19.6f;
    pose.p[2]=.52f;
    REQUIRE(slow.add(1033,pose,1088));
    CHECK(slow.present(1088,33).s.p[2]-slow.sample(1088).s.p[2]>.08f);
}

TEST_CASE("Remote wheels stay on their contact patch when damage arrives after motion", "[softpair][hubstrike]") {
    for (float radius:{.29f,.54f}) for (int w=0;w<4;++w) {
        const glm::vec3 rest(w%2 ? 1.f:-1.f,radius,w<2 ? -1.7f:1.7f);
        const glm::vec3 bend(w%2 ? -.74f:.74f,.2f,.31f);
        PhysVehicleState state;
        state.body=glm::rotate(glm::translate(glm::mat4(1),{72,3,-97}),1.47f,
                               glm::normalize(glm::vec3(.3f,1,.2f)));
        state.wheel[w]=state.body;
        // A collapsed tyre has a lower axle, but the same contact patch.
        const float radius_now=.72f*radius;
        const float travel=.035f-(radius-radius_now);
        net::CarState pose{};
        pose.susp[w]=remote_travel(travel,radius,radius_now);
        state.suspension[w]=net::unpack_car(net::pack_car(pose)).susp[w];
        place_remote_hub(state,w,rest,radius,{},false);
        const auto initial=state.wheel[w];
        const auto ground=glm::vec3(initial[3])-radius*glm::vec3(state.body[1]);
        for (int n=0;n<100;++n) place_remote_hub(state,w,rest,radius,cage_car::hub_shift(bend,radius),true);
        const auto contact=glm::vec3(state.wheel[w][3])-rolling_radius(state,w,radius)*glm::vec3(state.body[1]);
        const auto moved=glm::mat3(state.body)*cage_car::hub_shift(bend,radius);
        CHECK(glm::distance(contact,ground+moved)<.00003f);
        const auto true_pos=state.body*glm::vec4(rest+glm::vec3(0,travel,0),1);
        CHECK(glm::distance(glm::vec3(state.wheel[w][3]),glm::vec3(true_pos)+moved)<.0021f);
        CHECK(state.wheel[w][0]==initial[0]);
        place_remote_hub(state,w,rest,radius,{},false);
        CHECK(state.wheel[w]==initial);
        CHECK(rolling_radius(state,w,radius)==radius);
    }
}

TEST_CASE("Parked punctures lose pressure and a remote tyre follows its remaining support", "[stint][hubstrike]") {
    auto model=build("jeep");
    car_damage::State local,remote;
    local.reset(model.cage);
    remote.reset(model.cage);
    local.flat=1;
    local.parked(.10f);
    REQUIRE(local.history[0].pressure>0);
    REQUIRE(local.history[0].pressure<.75f);
    CHECK(local.history[1].pressure==1);
    local.history[2].lower=.9f;
    const auto bytes=car_damage::encode(local,2);
    uint8_t id=0;
    REQUIRE(car_damage::decode(bytes.data(),bytes.size(),id,remote));
    PhysVehicleState motion;
    motion.body=glm::mat4(1);
    constexpr float radius=.35f;
    for (int w=0;w<4;++w) {
        const auto& h=remote.history[w];
        place_remote_hub(motion,w,{1,radius,0},radius,{},bool(remote.flat&(1u<<w)),0,h);
        CHECK(std::abs(motion.rolling_scale[w]-local.history[w].supported_scale())<.005f);
        CHECK(std::abs(motion.wheel[w][3].y-rolling_radius(motion,w,radius))<1e-5f);
    }
    CHECK(motion.rolling_scale[0]<1);
    CHECK(motion.rolling_scale[0]>.72f);
    CHECK(motion.rolling_scale[2]<1);
    local.parked(1);
    CHECK(local.history[0].pressure==0);
    local.parked(-1);
    CHECK(local.history[0].pressure==0);
}

TEST_CASE("A replicated broken joint folds once and a repair restores steer and roll", "[netint][hubstrike]") {
    for (int w=0;w<4;++w) {
        PhysVehicleState state{};
        state.body=glm::rotate(glm::mat4(1),.6f,glm::vec3(0,1,0));
        state.steer=.3f;
        const glm::vec3 rest(w%2 ? 1.f:-1.f,.32f,w<2 ? -1.7f:1.7f);
        WheelHistory damage;
        auto pose=[&]() { place_remote_hub(state,w,rest,.32f,{},false,.78f,damage); return state.wheel[w]; };
        const auto whole=pose();
        damage.lower=1;
        const auto folded=pose();
        CHECK(pose()==folded);
        const auto up=glm::vec3(state.body[1]);
        // The sender removes the radius change from suspension travel.
        // A collapsed joint lowers the axle along body up only. Its
        // steering and fold rotations still pivot around that axle.
        const auto ground=glm::vec3(whole[3])-up*.32f;
        const auto centre=ground+up*(.64f*.32f);
        CHECK(glm::distance(glm::vec3(folded[3]),centre)<1e-6f);
        CHECK(std::abs(rolling_radius(state,w,.32f)-.64f*.32f)<1e-6f);
        CHECK(glm::dot(glm::vec3(folded[0]),up)*rest.x<-.8f);
        damage.lower=0; damage.upper=1;
        CHECK(glm::dot(glm::vec3(pose()[0]),up)*rest.x>.7f);
        CHECK(pose()[3]==folded[3]);
        damage.upper=0;
        CHECK(pose()==whole);
    }
}

TEST_CASE("A wheel-first strike can move one hub and flex the opposing door", "[softpair][hubstrike]") {
    float leftCOM=0;
    for (int side:{0,1}) for (bool reverse:{false,true}) {
        auto m=build("jeep");
        const auto car=build("saloon");
        const float axle=m.lo.z-.85f;
        m.p.d.wheel_pos[side].z=axle;
        // Both wheels must meet the same part of the opposing door.
        const float offset=m.p.d.wheel_pos[side].x-m.p.d.wheel_pos[0].x;
        Scene road;
        cage_car::Car a,b;
        a.init(m.p,glm::mat4(1));
        if (side==0) leftCOM=a.com().z;
        else CHECK(a.com().z==Catch::Approx(leftCOM));
        const auto p=glm::translate(glm::mat4(1),{offset,0,axle-m.p.d.wheel_radius-car.hi.x-.05f});
        b.init(car.p,glm::rotate(p,glm::radians(90.f),glm::vec3(0,1,0)));
        for (int i=0;i<60;++i) { a.step(kDt,road); b.step(kDt,road); }
        const auto z=[&] { return (glm::inverse(a.pose())*a.wheel(side).xf[3]).z; };
        const float z0=z();
        a.start_motion({0,0,-18},0);
        float vibration=0;
        int contacts=0,panels=0;
        for (int i=0;i<3;++i) {
            const auto h=reverse ? b.step_pair(kDt,road,a,road):a.step_pair(kDt,road,b,road);
            contacts+=h.contacts;
            panels+=h.wheel_panel_contacts;
            vibration=std::max(vibration,b.skin().energy());
        }
        const auto& c=a.corner(side);
        CAPTURE(side,reverse,contacts,panels,vibration,c.severity,c.bend.z,z0,z());
        REQUIRE(panels>0);
        CHECK(panels==contacts);
        CHECK(vibration>0);
        CHECK(c.bend.z>.1f);
        CHECK(z()>z0+.01f);
        CHECK(c.tie>0);
        CHECK(c.rim>0);
        for (int w=0;w<4;++w) if (w!=side) CHECK(a.corner(w).severity==0);
        a.teleport(glm::mat4(1));
        CHECK(a.corner(side).pulse==glm::vec3(0));
        CHECK(a.corner(side).severity>0);
        a.init(m.p,glm::mat4(1));
        CHECK(a.corner(side).severity==0);
    }
}

TEST_CASE("The Apex 8 can put two wheels on the Northbank rumble strip at speed", "[racecars][racekerb]") {
    const Kind spec{"apex8","car.json",825.f};
    auto model=build(spec.dir,1,&spec);
    REQUIRE(model.real);
    northbank::race_tune(model.p.d,true);
    NorthbankStrip road;
    for (float speed:{35.f,60.f,75.f}) {
        CAPTURE(speed);
        cage_car::Car car;
        car.init(model.p,glm::translate(glm::mat4(1),{-4.93f,0.f,0.f}));
        TrackSetup setup; setup.active=true;
        car.track_setup(setup,0);
        for (int i=0;i<100;++i) car.step(kDt,road);
        car.start_motion({0,0,-speed},0);
        float lift=0, stop=0, bend=0;
        int samples=0;
        for (int i=0;i<120;++i) {
            car.step(kDt,road);
            REQUIRE(car.finite());
            const float top=road.height(glm::vec3(car.wheel(0).xf[3]));
            lift=std::max(lift,top);
            if (top>.03f) ++samples;
            for (int w=0;w<4;++w) {
                stop=std::max(stop,car.corner(w).strut);
                bend=std::max(bend,car.corner(w).severity);
            }
        }
        std::printf("[racekerb] %.0f m/s lift %.1f mm samples %d exit %.2f strut %.3f bend %.3f\n",
                    speed,lift*1000,samples,-car.velocity().z,stop,bend);
        CHECK(lift>.06f);
        CHECK(samples>10);
        CHECK(car.resets()==0);
        CHECK(-car.velocity().z>speed*.75f);
        CHECK(car.rotation()[1].y>.96f);
        CHECK(stop<.1f);
        CHECK(bend<.1f);
        for (int w=0;w<4;++w) CHECK(car.corner(w).failures==0);
    }
}

TEST_CASE("A light rub can become a second strike without separating the cars", "[racefield][impactpulse]") {
    cage_car::ImpactPulse pulse;
    auto sample=[&](float closing,float impulse) {
        pulse.advance(kDt);
        return pulse.load(closing,{impulse,0,0},1000,2000);
    };
    const auto brush=sample(8,20);
    CHECK_FALSE(brush.bang);
    CHECK_FALSE(brush.debris);
    for (int tick=0;tick<60;++tick) {
        const auto rub=sample(.15f,3.f);
        REQUIRE_FALSE(rub.bang);
        REQUIRE_FALSE(rub.debris);
    }
    const auto hit=sample(18.f,1200);
    CHECK(hit.bang);
    CHECK_FALSE(hit.debris);
    CHECK(hit.closing==18.f);
    const auto crush=sample(12.f,4200);
    CHECK_FALSE(crush.bang);
    CHECK(crush.debris);
    CHECK(crush.caution);
    CHECK_FALSE(crush.severe);
    CHECK(crush.delta_v==Catch::Approx(5.4f));
    const auto hard=sample(9.f,6000);
    CHECK(hard.severe);
    CHECK_FALSE(hard.caution);
    CHECK_FALSE(hard.debris);
    for (int tick=0;tick<90;++tick) {
        const auto push=sample(.1f,15.f);
        REQUIRE_FALSE((push.bang || push.debris || push.caution || push.severe));
    }
    const auto tap=sample(2.f,380);
    CHECK(tap.bang);
    CHECK(tap.closing==2.f);
    CHECK_FALSE(tap.debris);
    CHECK_FALSE(tap.caution);
    for (int i=0;i<15;++i) pulse.advance(kDt);
    CHECK(sample(3,400).bang);
}

TEST_CASE("A traffic collision gives one sound and one debris event across frame rates", "[impactpulse]") {
    const auto model=build("saloon",1);
    auto d=model.p.d;
    d.cage=true;
    d.cage_nodes=model.p.nodes;
    d.cage_beams=model.p.beams;
    const PhysicsWorld::StaticBox box{.5f*(model.hi+model.lo),.5f*(model.hi-model.lo)};
    d.boxes.push_back(box);
    auto run=[&](int ticks) {
        PhysicsWorld world;
        const PhysicsWorld::StaticBox floor{{0,-1,0},{24,1,24}};
        world.add_static_boxes(&floor,1);
        world.vehicle_create(d);
        world.vehicle_teleport({0,0,0},0);
        const auto start=glm::translate(glm::mat4(1),{.2f,0,model.hi.z-model.lo.z+.4f});
        const PhysicsWorld::CarBody other{73,start,&box,1};
        world.vehicle_set_cars(&other,1,kDt);
        REQUIRE(world.vehicle_start_pair(73,d,start,{0,0,-18},0,nullptr));
        std::vector<PhysicsWorld::CarPush> pushes;
        int bangs=0,debris=0;
        float speed=0;
        for (int i=0;i<48;i+=ticks) {
            for (int k=0;k<ticks;++k) world.step(kDt);
            world.vehicle_take_car_pushes(pushes);
            for (const auto& push:pushes) if (push.soft) {
                bangs+=push.soft->bang_speed>0;
                debris+=push.soft->debris_speed>0;
                speed=std::max(speed,push.soft->bang_speed);
            }
        }
        CHECK(bangs==1);
        CHECK(debris==1);
        CHECK(speed>14.f);
        return speed;
    };
    const auto fine=run(1);
    const auto coarse=run(4);
    CHECK(coarse==Catch::Approx(fine));
}

TEST_CASE("Northbank rivals move on display frames between physics ticks", "[racefield][racecars][raceframes]") {
    bool formula=true;
    SECTION("Formula") {}
    SECTION("GT") { formula=false; }
    const Kind spec=formula ? Kind{"apex8","car.json",825.f} : Kind{"comet27","car.json",1325.f};
    auto model=build(spec.dir,1,&spec);
    REQUIRE(model.real);
    northbank::race_tune(model.p.d,formula);
    Scene road;
    for (int hz : {60,90,144,240,0}) {
        CAPTURE(hz);
        cage_car::Car player,rival;
        player.init(model.p,glm::translate(glm::mat4(1),{20,0,0}));
        rival.init(model.p,glm::mat4(1));
        for (int i=0;i<80;++i) rival.step(kDt,road);
        rival.start_motion({0,0,-45.f},0);
        cage_car::RaceField field;
        cage_car::RaceMotion motion;
        PhysVehicleState drawn{};
        float acc=0, last=0, last_raw=0, worst=0, worst_raw=0;
        int raw_holds=0, holds=0;
        for (int frame=0;frame<250;++frame) {
            // The mixed cadence includes several consecutive no-step frames
            // and frames with three ticks. Rebuild the field as the game does.
            constexpr float ms[]{3,3,14,25,5,10};
            const float dt=hz ? 1.f/hz : .001f*ms[frame%6];
            field.begin(&player);
            REQUIRE(field.add(&rival,rival,road,&motion));
            acc+=dt;
            while (acc>=kDt) {
                // The driver can leave the shared field and rejoin it.
                if (frame>=80 && frame<160) {
                    motion.capture(rival);
                    rival.step(kDt,road);
                    player.step(kDt,road);
                } else field.step(kDt,player,road);
                acc-=kDt;
            }
            rival.read_motion(drawn);
            const float raw=drawn.body[3].z;
            motion.present(drawn,acc/kDt,false);
            const float z=drawn.body[3].z;
            if (frame>=5) {
                if (raw==last_raw) ++raw_holds;
                if (z==last) ++holds;
                const float speed=(last-z)/dt;
                worst=std::max(worst,std::abs(speed+drawn.velocity.z));
                worst_raw=std::max(worst_raw,std::abs((last_raw-raw)/dt+drawn.velocity.z));
                CHECK(z<last);
                CHECK(rival.pose()[3].z==raw);
                for (int w=0;w<4;++w) {
                    const float offset=drawn.wheel[w][3].z-z;
                    const float physical=rival.wheel(w).xf[3].z-raw;
                    REQUIRE(std::abs(offset-physical)<.02f);
                }
            }
            last_raw=raw; last=z;
        }
        std::printf("[raceframes] %s %d Hz, repeated frames %d -> %d, peak speed error %.3f -> %.3f m/s\n",
                    formula ? "Formula":"GT",hz,raw_holds,holds,worst_raw,worst);
        if (hz==90) CHECK(worst_raw>10.f);
        if (hz>120 || !hz) CHECK(raw_holds>0);
        CHECK(holds==0);
        CHECK(worst<1.f);
        // Returning a car to the grid breaks history, including when
        // the next frame is too short to advance physics.
        rival.teleport(glm::translate(glm::mat4(1),{125,0,100}));
        rival.read_motion(drawn);
        motion.present(drawn,.5f,true);
        CHECK(drawn.body==rival.pose());
        motion.present(drawn,.75f,false);
        CHECK(drawn.body==rival.pose());
    }
}

TEST_CASE("Race poses follow the shortest rotation across the yaw wrap", "[racefield][raceframes]") {
    PhysVehicleState past{},now{};
    const glm::vec3 up(0,1,0);
    past.body=glm::rotate(glm::mat4(1),glm::radians(179.f),up);
    now.body=glm::rotate(glm::mat4(1),glm::radians(-179.f),up);
    now.velocity={1,0,40};
    for (int w=0;w<4;++w) {
        past.wheel[w]=past.body;
        now.wheel[w]=now.body;
        past.rolling_scale[w]=.96f;
        now.rolling_scale[w]=1.f;
    }
    vehicle_pose::interpolate(now,past,.5f);
    CHECK(now.body[2].z<-.9999f);
    CHECK(now.wheel[0][2].z<-.9999f);
    CHECK(std::abs(now.rolling_scale[3]-.98f)<1e-5f);
    CHECK(now.velocity.z==40.f);
}

TEST_CASE("Race entrants hit the driven chassis on the same physics tick", "[racefield][racecars]") {
    const auto body=build("sportscar",1);
    REQUIRE(body.real);
    auto d=body.p.d;
    d.cage=true;
    d.cage_nodes=body.p.nodes;
    d.cage_beams=body.p.beams;
    d.boxes.push_back({.5f*(body.hi+body.lo),.5f*(body.hi-body.lo)});
    PhysicsWorld world;
    const PhysicsWorld::StaticBox floor{{0,-1,0},{80,1,80}};
    world.add_static_boxes(&floor,1);
    world.vehicle_create(d);
    REQUIRE(world.vehicle_is_cage());
    world.vehicle_teleport({0,0,0},0);
    Scene road;
    cage_car::Car rival;
    rival.init(body.p,glm::translate(glm::mat4(1),{.55f,0,body.hi.z-body.lo.z+.35f}));
    for (int i=0;i<60;++i) {
        world.step(kDt);
        rival.step(kDt,road);
    }
    rival.start_motion({0,0,-24},0);
    cage_car::RaceField field;
    field.begin(&world);
    REQUIRE(field.add(&rival,rival,road));
    CHECK_FALSE(field.add(&world,rival,road));
    CHECK_FALSE(field.add(&road,rival,road));
    world.vehicle_race_field(&field);
    for (int tick=0;tick<36;++tick) world.step(kDt);
    world.vehicle_race_field(nullptr);
    const auto& hit=field.impacts[0][1];
    REQUIRE(field.ticks==36);
    CHECK(field.coupled>0);
    CHECK(hit.closing>15.f);
    CHECK(hit.impulse>5000);
    CHECK(hit.bang);
    CHECK(hit.caution);
    CHECK(hit.delta_v>5.f);
    CHECK(hit.depth>0);
    CHECK(hit.depth<.09f);
    CHECK(hit.normal.z>.7f);
    CHECK(hit.local_a.z>0);
    CHECK(hit.local_b.z<0);
    PhysicsWorld::VehicleState player;
    REQUIRE(world.vehicle_state(player));
    CHECK(player.velocity.z< -4.f);
    CHECK(rival.velocity().z> -20.f);
    CHECK(!world.vehicle_has_pair());
    std::vector<glm::vec3> nodes;
    std::vector<float> rest;
    CHECK(world.vehicle_take_cage_bent(nodes,rest));
    CHECK(rival.take_bent(nodes,rest));
    CHECK_FALSE(rival.take_bent(nodes,rest));
    const auto left=rival.com();
    world.step(kDt);
    CHECK(glm::distance(rival.com(),left)==0.f);
    field.begin(&world);
    CHECK_FALSE(field.contains(&rival));
    REQUIRE(field.add(&rival,rival,road));
    CHECK(field.impacts[0][1].impulse==0.f);
    CHECK(field.entries[1].dents.empty());
}

TEST_CASE("Two rivals can hit each other without advancing a distant driver twice", "[racefield][racecars]") {
    const auto body=build("banger",1);
    REQUIRE(body.real);
    Scene road;
    cage_car::Car player,a,b,control;
    const auto far=glm::translate(glm::mat4(1),{30,0,0});
    player.init(body.p,far);
    control.init(body.p,far);
    a.init(body.p,glm::translate(glm::mat4(1),{0,0,body.hi.z-body.lo.z+.25f}));
    b.init(body.p,glm::mat4(1));
    a.start_motion({0,0,-20},0);
    for (auto* c:{&player,&control}) c->start_motion({0,0,-12},0);
    cage_car::RaceField field;
    field.begin(&player);
    REQUIRE(field.add(&a,a,road));
    REQUIRE(field.add(&b,b,road));
    for (int i=0;i<60;++i) {
        field.step(kDt,player,road);
        control.step(kDt,road);
        REQUIRE(a.finite());
        REQUIRE(b.finite());
    }
    CHECK(field.impacts[1][2].impulse>3000);
    CHECK(field.impacts[0][1].impulse==0);
    CHECK(field.impacts[0][2].impulse==0);
    CHECK(field.entries[0].dents.empty());
    CHECK(glm::distance(player.com(),control.com())<1.e-5f);
    CHECK(glm::distance(player.velocity(),control.velocity())<1.e-5f);
    CHECK(b.velocity().z< -3.f);
}

TEST_CASE("A race pile-up transfers the hit down the queue once across render frames", "[racefield][racecars]") {
    const auto body=build("banger",1);
    REQUIRE(body.real);
    Scene road;
    const float spacing=body.hi.z-body.lo.z+.18f;
    auto run=[&](int ticks) {
        cage_car::Car front,middle,rear;
        front.init(body.p,glm::mat4(1));
        middle.init(body.p,glm::translate(glm::mat4(1),{0,0,spacing}));
        rear.init(body.p,glm::translate(glm::mat4(1),{0,0,2*spacing}));
        rear.start_motion({0,0,-29},0);
        cage_car::RaceField field;
        int bangs=0,flags=0;
        float push=0,peak=0;
        for (int t=0;t<36;t+=ticks) {
            field.begin(&front);
            // Put the connecting car last to exercise transitive grouping.
            REQUIRE(field.add(&rear,rear,road));
            REQUIRE(field.add(&middle,middle,road));
            field.step(0,front,road);
            CHECK(field.ticks==0);
            CHECK_FALSE(field.impacts[1][2].bang);
            for (int k=0;k<ticks;++k) field.step(kDt,front,road);
            const auto& hit=field.impacts[1][2];
            bangs+=hit.bang;
            flags+=hit.caution;
            peak=std::max(peak,hit.delta_v);
            push+=field.impacts[0][2].impulse;
            CHECK(field.impacts[0][1].impulse==0);
        }
        CHECK(bangs==1);
        CHECK(flags==1);
        CHECK(peak>5.f);
        CHECK(push>1000);
        CHECK(front.velocity().z< -2.f);
        REQUIRE(front.finite());
        REQUIRE(middle.finite());
        REQUIRE(rear.finite());
        return glm::vec3(front.velocity().z,middle.velocity().z,peak);
    };
    const auto fine=run(1);
    CHECK(glm::distance(fine,run(4))<1.e-4f);
}

TEST_CASE("Physics world delivers each struck wheel to its own vehicle", "[softpair][hubstrike]") {
    const auto car=build("jeep");
    auto d=car.p.d;
    d.cage=true;
    d.cage_nodes=car.p.nodes;
    d.cage_beams=car.p.beams;
    const float axle=std::max(-car.lo.z,car.hi.z)+.75f;
    // The approaching car hits the other car's rear left tyre first.
    d.wheel_pos[0].z=-axle;
    d.wheel_pos[2].z=axle;
    const PhysicsWorld::StaticBox box{.5f*(car.hi+car.lo),.5f*(car.hi-car.lo)};
    d.boxes.push_back(box);
    PhysicsWorld world;
    const PhysicsWorld::StaticBox floor{{0,-1,0},{24,1,24}};
    world.add_static_boxes(&floor,1);
    world.vehicle_create(d);
    REQUIRE(world.vehicle_is_cage());
    const auto start=glm::translate(glm::mat4(1),{0,0,2*(axle+d.wheel_radius)+.05f});
    const PhysicsWorld::CarBody other{73,start,&box,1};
    world.vehicle_set_cars(&other,1,kDt);
    REQUIRE(world.vehicle_start_pair(73,d,start,{0,0,-18},0,nullptr));
    for (int i=0;i<3;++i) world.step(kDt);
    std::vector<PhysicsWorld::CarPush> pushes;
    world.vehicle_take_car_pushes(pushes);
    REQUIRE(pushes.size()==1);
    REQUIRE(pushes.front().soft);
    const auto& soft=*pushes.front().soft;
    glm::vec3 driver_hub[4]{};
    float driver_arms[4]{};
    REQUIRE(world.vehicle_hub_bends(driver_hub,driver_arms));
    CHECK(driver_hub[2].z<-.1f);
    CHECK(soft.partner_hub[0].z>.1f);
    for (int w=0;w<4;++w) {
        if(w!=2) CHECK(driver_hub[w]==glm::vec3(0));
        if(w!=0) CHECK(soft.partner_hub[w]==glm::vec3(0));
    }
    // A remote driver takes over during the impact. Keep the same car
    // registered, but stop feeding its local simulated pose and pushes.
    auto remote=other;
    remote.allow_pair=false;
    world.vehicle_set_cars(&remote,1,kDt);
    CHECK_FALSE(world.vehicle_in_pair(73));
    CHECK_FALSE(world.vehicle_start_pair(73,d,start,{0,0,-18},0,nullptr));
    remote.allow_pair=true;
    world.vehicle_set_cars(&remote,1,kDt);
    REQUIRE(world.vehicle_start_pair(73,d,start,{0,0,-18},0,nullptr));
}

TEST_CASE("A bent hub keeps its alignment and puncture when leaving a crash", "[softpair][hubstrike]") {
    using namespace car_damage;
    std::vector<glm::vec3> body;
    const auto car=build("saloon",0,nullptr,&body);
    const auto cage=build_cage(body.data(),body.size(),car.lo,car.hi);
    for (int w=0;w<4;++w) {
        State state;
        state.reset(cage);
        glm::vec3 hubs[4]{};
        const float inward=w%2 ? -1.f:1.f;
        hubs[w]={inward*.9f,0,.2f};
        REQUIRE(hub_damage(state,hubs,car.p.d.wheel_pos));
        CHECK(state.wheel_hp[w]<.3f*kWheelHp);
        CHECK(state.axle_grip(w)<.7f);
        CHECK(state.align[w].camber*inward>.1f);
        CHECK(state.flat==(1u<<w));
        for (int i=0;i<4;++i) if(i!=w) CHECK(state.wheel_hp[i]==kWheelHp);
        cage_car::Car resumed;
        resumed.init(car.p,glm::mat4(1));
        PhysicsWorld::WheelFit fit[4]{};
        fit[w].hub_bend=state.hub_bend[w];
        float grip[4]{1,1,1,1},drag[4]{};
        resumed.set_surface(grip,drag,fit);
        CHECK(resumed.corner(w).bend==hubs[w]);
        CHECK(resumed.corner(w).tie>.98f);
        const auto gen=state.gen;
        CHECK_FALSE(hub_damage(state,hubs,car.p.d.wheel_pos));
        CHECK(gen==state.gen);
        const auto packet=encode(state,9);
        State other;
        other.reset(cage);
        uint8_t id=0;
        REQUIRE(decode(packet.data(),packet.size(),id,other));
        CHECK(other.flat==state.flat);
        CHECK(glm::distance(other.hub_bend[w],state.hub_bend[w])<.00003f);
        CHECK(std::abs(other.wheel_hp[w]-state.wheel_hp[w])<.30f);
        CHECK(std::abs(other.axle_grip(w)-state.axle_grip(w))<.004f);
        resumed.init(car.p,glm::mat4(1));
        fit[w].hub_bend=other.hub_bend[w];
        fit[w].flat=(other.flat & (1u<<w))!=0;
        for (int i=0;i<8;++i) resumed.set_surface(grip,drag,fit);
        CHECK(resumed.corner(w).bend==other.hub_bend[w]);
        CHECK(resumed.corner(w).tie>.98f);
        CHECK(std::abs(other.align[w].toe-state.align[w].toe)<.002f);
        CHECK(std::abs(other.align[w].camber-state.align[w].camber)<.002f);
        state.reset(cage);
        CHECK(state.wheel_hp[w]==kWheelHp);
        CHECK(state.hub_bend[w]==glm::vec3(0));
        CHECK(state.flat==0);
        CHECK(state.align[w].toe==0);
    }
}

TEST_CASE("A rotating tyre contacts the current sheet, including a folded face", "[softpair][wheelpanel]") {
    glm::vec3 face[]{{0,0,-1},{0,1,-1},{0,0,1},{0,1,1}};
    const glm::vec3 outward(-1,0,0);
    car_response::TyreSurface tread{{-.27f,.5f,0},{0,0,1},.30f,.12f};
    car_response::PanelContact h;
    tread.test(h,face,0,1,3,outward);
    tread.test(h,face,0,3,2,outward);
    REQUIRE(h.depth == Catch::Approx(.03f));
    CHECK(h.normal.x == Catch::Approx(1.f));
    CHECK(h.weight.x+h.weight.y+h.weight.z == Catch::Approx(1.f));
    CHECK(glm::length(h.point-glm::vec3(0,.5f,0)) < 1.e-5f);
    tread.axle={1,0,0};
    h={};
    tread.test(h,face,0,1,3,outward);
    CHECK(h.depth == 0.f);
    tread.hub.x=-.10f;
    tread.test(h,face,0,1,3,outward);
    CHECK(h.depth == Catch::Approx(.02f));
    CHECK(glm::length(h.spin_arm) == 0.f);
    tread.axle=glm::normalize(glm::vec3(1,.01f,0));
    h={};
    tread.test(h,face,0,1,3,outward);
    tread.test(h,face,0,3,2,outward);
    CHECK(h.depth>0);
    CHECK(glm::length(h.spin_arm)>.01f);
    CHECK(glm::length(h.spin_arm)<.05f);
    CHECK(std::abs(glm::dot(h.spin_arm,h.normal))<1e-5f);
    for (auto& p:face) p.x+=.10f;
    h={};
    tread.test(h,face,0,1,3,outward);
    CHECK(h.depth == 0.f);
    face[1]=face[0];
    tread.test(h,face,0,1,3,outward);
    CHECK(h.depth == 0.f);
}

TEST_CASE("Exposed tyres load a side panel before the chassis reaches it", "[softpair][wheelpanel]") {
    auto jeep=build("jeep");
    const auto car=build("saloon");
    for (bool crowd : {false,true}) for (bool reverse : {false,true}) for (int setup=0;setup<3;++setup) {
        auto m=jeep;
        // Move only the front axle into the open. The bumper cannot
        // reach the saloon in this interval, even with no braking.
        const float axle=jeep.lo.z-.65f;
        if (setup!=0) for (int w=0; w<2; ++w) m.p.d.wheel_pos[w].z=axle;
        Scene road;
        cage_car::Car a,b;
        a.init(m.p,glm::mat4(1));
        const auto p=glm::translate(glm::mat4(1),{0,0,axle-m.p.d.wheel_radius-car.hi.x-.05f});
        b.init(car.p,glm::rotate(p,glm::radians(90.f),glm::vec3(0,1,0)));
        for (int i=0;i<60;++i) { a.step(kDt,road); b.step(kDt,road); }
        if (setup==2) { a.wheel_off(0); a.wheel_off(1); }
        a.start_motion({0,0,-11},0);
        const float e0=a.energy()+b.energy();
        float work=0,peak=0,normal=0;
        int contacts=0, panels=0;
        cage_car::Car far[3];
        cage_car::Car* group[]{reverse?&b:&a,reverse?&a:&b,far,far+1,far+2};
        cage_car::World* worlds[]{&road,&road,&road,&road,&road};
        if (crowd) for (int i=0;i<3;++i)
            far[i].init(car.p,glm::translate(glm::mat4(1),{20.f+15.f*i,0,0}));
        for (int i=0;i<5;++i) {
            const auto h=cage_car::Car::step_group(kDt,group,worlds,crowd ? 5:2).edge[0][1];
            peak=std::max(peak,(a.energy()+b.energy())/e0);
            contacts+=h.contacts;
            panels+=h.wheel_panel_contacts;
            work+=h.tyre_work;
            if (h.strongest>0) normal=h.normal.z;
        }
        float dent=0;
        for (float d:b.skin().depth) dent=std::max(dent,d);
        CAPTURE(crowd,reverse,setup,work,contacts,panels,peak,normal,dent);
        CHECK(peak<1.02f);
        if (setup==1) {
            CHECK(panels>0);
            CHECK(dent>.0001f);
            CHECK(work>0);
            CHECK(b.velocity().z<-.01f);
            CHECK((reverse ? normal:-normal)>.70f);
        } else CHECK(contacts==0);
    }
}

TEST_CASE("Tread friction spends the relative spin energy and respects the grip limit", "[softpair][tyreimpact]") {
    using namespace car_response;
    const glm::vec3 axle(1,0,0), n(0,0,-1);
    const auto a=tread_arm(axle,n,n*.3f,.30f);
    const auto b=tread_arm(axle,-n,-n*.3f,.30f);
    CHECK(a.y == Catch::Approx(-.30f));
    CHECK(b.y == Catch::Approx(.30f));
    CHECK(glm::length(tread_arm(axle,axle,axle*.1f,.30f)) == 0.f);
    CHECK(glm::length(tread_arm(axle,axle,{0,0,.8f},.30f)) == Catch::Approx(.30f));
    const auto no_slip=rub_treads({0,0,-8},n,.02f,10.f,a,20.f,1.f,b,-20.f,1.f);
    CHECK(no_slip.work == 0.f);
    CHECK(glm::length(no_slip.impulse) == 0.f);
    for (float j : {0.f, 3.f, 1000.f}) for (float spin : {-28.f, 28.f}) {
        const auto h=rub_treads({0,0,-8},n,.02f,j,a,spin,1.f,b,spin,.5f);
        const float initial=1.5f*spin*spin;
        const float sa=spin+h.spin_a, sb=spin+h.spin_b;
        const float after=.5f*sa*sa+sb*sb+.5f*.02f*glm::dot(h.impulse,h.impulse);
        CHECK(after<=initial+.001f);
        CHECK(initial-after == Catch::Approx(h.work).margin(.001f));
        CHECK(glm::length(h.impulse)<=.6f*j+.001f);
        CHECK(glm::dot(n,h.impulse)==0.f);
        if (j>0) CHECK(h.spin_a*spin<0);
        if (j==1000) CHECK(glm::length(sa*a-sb*b-.02f*h.impulse)<.001f);
    }
}

TEST_CASE("Impact directions separate a corner crash from one broad bumper blow", "[impactfaces][car_damage]") {
    const glm::vec3 front(0,0,-1),side(1,0,0);
    for (bool reverse:{false,true}) {
        car_impact::Contacts contacts;
        const car_impact::Blow left{{-.75f,.6f,-2},front,18,4,false};
        const car_impact::Blow right{{.75f,.6f,-2},front,18,4,false};
        const car_impact::Blow door{{1,.5f,-1},side,6,9,false};
        contacts.add(reverse ? door:left);
        contacts.add(right);
        contacts.add(reverse ? left:door);
        car_impact::Blow b;
        REQUIRE(contacts.take(b));
        CHECK(b.point.x==0);
        CHECK(b.half_width==.75f);
        CHECK(b.closing==18);
        CHECK(b.slide==4);
        REQUIRE(contacts.take(b));
        CHECK(b.point.x==1);
        CHECK(b.half_width==0);
        CHECK(b.closing==6);
        CHECK_FALSE(contacts.take(b));
    }
    car_impact::Contacts samples;
    for (int i=0;i<64;++i) samples.add({{0,0,0},side,3,14,false});
    samples.add({{0,0,0},front,14,3,false});
    car_impact::Blow b;
    REQUIRE(samples.take(b));
    CHECK(b.closing==14);
    REQUIRE(samples.take(b));
    CHECK(b.closing==3);
    CHECK_FALSE(samples.take(b));
    samples.add({{0,0,0},front,20,0,false});
    samples.add({{0,0,0},{.8660254f,0,-.5f},10,0,false});
    REQUIRE(samples.take(b));
    CHECK_FALSE(samples.take(b));
}

TEST_CASE("A broad impact loads both rails once and a narrow overlap stays local", "[impactfaces][car_damage]") {
    // A car facing world X, with the bumper extending along world Z.
    const glm::vec3 right(0,0,1),front(1,0,0);
    auto measure=[&](float x,float speed,float z) {
        car_impact::Contacts contacts;
        contacts.add({{2,.45f,-.8f},front,20,0,false});
        contacts.add({{x,.45f,z},front,speed,0,false});
        car_impact::Blow b;
        REQUIRE(contacts.take(b,right));
        CHECK_FALSE(contacts.take(b,right));
        return b;
    };
    const auto full=measure(2,20,.8f);
    CHECK(full.half_width==Catch::Approx(.8f));
    CHECK(measure(2,3,.8f).half_width==0);
    CHECK(measure(1.5f,20,.8f).half_width==0);
    const auto offset=measure(2,20,-.3f);
    CHECK(offset.half_width==Catch::Approx(.25f));

    const auto cage=car_damage::build_cage(nullptr,0,{-1,0,-2},{1,1.4f,2});
    for (float end:{-1.f,1.f}) {
        auto bend=[&](float x,float width,float speed) {
            car_damage::State state;
            state.reset(cage);
            car_damage::hit(state,{}, {x,.45f,end*2},{0,0,-end},speed,0,1,true,width);
            const auto first=end<0 ? 0u:4u*(car_damage::kStations-1);
            auto depth=[&](unsigned i){return end*(cage.pos[i].z-state.cage.pos[i].z);};
            return glm::vec2(depth(first),depth(first+1));
        };
        const auto broad=bend(0,full.half_width,20);
        const auto narrow=bend(0,0,20);
        const auto partial=bend(offset.point.z,offset.half_width,20);
        CHECK(broad.x>narrow.x+.06f);
        CHECK(broad.y>narrow.y+.06f);
        CHECK(std::abs(broad.x-broad.y)<.02f);
        CHECK(partial.x>partial.y+.10f);
        CHECK(std::max(broad.x,broad.y)<=.50f);
        const auto light=bend(0,full.half_width,30.f/3.6f);
        CHECK(car_engine::health(std::max(light.x,light.y),0)==1.f);
    }
}

TEST_CASE("A broadside follows the door line and ignores trailing scuffs", "[impactfaces][car_damage]") {
    const glm::vec3 right(0,0,1),back(-1,0,0),centre(4,.45f,9);
    for (bool reverse:{false,true}) {
        for (bool broad:{false,true}) {
            car_impact::Contacts contacts;
            const car_impact::Blow hard{centre-1.25f*back,right,11,4,false};
            const car_impact::Blow scuff{centre+1.9f*back,right,2,34,false};
            contacts.add(reverse ? scuff:hard);
            if (broad) {
                contacts.add({centre+1.25f*back,right,11,4,false});
                contacts.add(hard); // two triangles at one arch
            }
            contacts.add(reverse ? hard:scuff);
            car_impact::Blow b;
            REQUIRE(contacts.take(b,right,back));
            CHECK(b.half_width==(broad ? 1.25f:0.f));
            CHECK(glm::distance(b.point,broad ? centre:hard.point)<.001f);
            CHECK(b.slide==4);
            CHECK_FALSE(contacts.take(b,right,back));
        }
    }
}

TEST_CASE("Wall, post and scrape load different parts of the same side", "[impactfaces][car_damage][wallslide]") {
    using namespace car_damage;
    const auto cage=build_cage(nullptr,0,{-1,0,-2},{1,1.4f,2});
    Pieces pc{};
    pc.wheel_r=.32f;
    for (int w=0;w<4;++w)
        pc.wheel[w]={w%2 ? .9f:-.9f,.38f,w>=2 ? 1.25f:-1.25f};
    for (int w:{kWinDoorL,kWinDoorR}) {
        pc.whas[w]=true;
        pc.wc[w]={w==kWinDoorL ? -.95f:.95f,.8f,1.15f};
        pc.wh[w]={.05f,.24f,.2f};
    }
    for (float side:{-1.f,1.f}) {
        auto strike=[&](float z,float reach,float closing,float slide) {
            State s;
            s.reset(cage);
            hit(s,pc,{side,.45f,z},{-side,0,0},closing,slide,1,true,reach);
            return s;
        };
        const auto wall=strike(0,1.25f,11,4),post=strike(0,0,11,4);
        const auto arch=strike(-1.25f,0,11,4),scrape=strike(0,1.25f,.5f,36);
        const int front=side<0 ? 0:1, glass=side<0 ? kWinDoorL:kWinDoorR;
        CAPTURE(side);
        for (int w=0;w<4;++w) {
            CHECK((wall.wheel_hp[w]<kWheelHp)==(w%2==front));
            CHECK((wall.align[w].toe!=0)==(w%2==front));
            CHECK((arch.wheel_hp[w]<kWheelHp)==(w==front));
            CHECK(post.wheel_hp[w]==kWheelHp);
            CHECK(scrape.wheel_hp[w]==kWheelHp);
            CHECK(scrape.align[w].camber==0);
        }
        CHECK(wall.win_hp[glass]<post.win_hp[glass]);
        CHECK(scrape.lost==0);
        CHECK_FALSE(scrape.marks.empty());
        float wall_crush=0,post_crush=0;
        for (size_t i=0;i<cage.pos.size();++i) {
            if (cage.pos[i].x*side<.6f || std::abs(cage.pos[i].z)<.75f) continue;
            wall_crush+=side*(cage.pos[i].x-wall.cage.pos[i].x);
            post_crush+=side*(cage.pos[i].x-post.cage.pos[i].x);
        }
        CHECK(wall_crush>post_crush+.1f);
    }
}

TEST_CASE("A stronger pulse spends only its extra energy and leaves other faces available", "[impactfaces][car_damage]") {
    car_impact::History history;
    const glm::vec3 front(0,0,-1),side(1,0,0);
    CHECK(history.absorb(front,12)==12);
    history.advance(.05f);
    CHECK(history.absorb(side,4)==4);
    CHECK(history.absorb(-front,8)==8);
    CHECK(history.absorb(front,9)==0);
    const float extra=history.absorb(front,15);
    CHECK(extra*extra+12*12==Catch::Approx(15*15));
    CHECK(history.absorb(front,15)==0);
    history.advance(.26f);
    CHECK(history.absorb(front,8)==8);
    CHECK(history.absorb(side,3)==0);
}

TEST_CASE("Separate strikes on the two arches survive the same crush pulse", "[impactfaces][car_damage][repeatdamage]") {
    using namespace car_damage;
    const auto cage=build_cage(nullptr,0,{-1,0,-2},{1,1.4f,2});
    Pieces pc{};
    pc.wheel_r=.32f;
    for (int w=0;w<4;++w) pc.wheel[w]={w%2 ? .9f:-.9f,.38f,w>=2 ? 1.25f:-1.25f};
    for (int front:{0,1}) for (bool reverse:{false,true}) {
        State s;
        s.reset(cage);
        car_impact::History history;
        const glm::vec3 normal(front ? 1.f:-1.f,0,0);
        const int first=front+(reverse ? 2:0),second=first^2;
        auto impact=[&](int wheel,float closing) {
            const auto point=pc.wheel[wheel];
            const float speed=history.absorb(normal,closing,point);
            if (speed>1) hit(s,pc,point,-normal,speed,0,1,true);
            return speed;
        };
        CHECK(impact(first,12)==12);
        const auto first_hp=s.wheel_hp[first];
        REQUIRE(first_hp<kWheelHp);
        CHECK(s.wheel_hp[second]==kWheelHp);
        history.advance(.08f);
        CHECK(impact(second,10)==10);
        CHECK(s.wheel_hp[second]<kWheelHp);
        CHECK(s.wheel_hp[first]==first_hp);
        CHECK(s.wheel_hp[first^1]==kWheelHp);
        CHECK(s.wheel_hp[second^1]==kWheelHp);
        CHECK(impact(first,12)==0);
        CHECK(impact(second,10)==0);
        CHECK(history.absorb(normal,13,pc.wheel[second])==Catch::Approx(std::sqrt(69.f)));
        CHECK(history.absorb(normal,13,pc.wheel[first])==Catch::Approx(5.f));
    }
}

TEST_CASE("A loaded span and a travelling contact each spend their energy once", "[impactfaces][repeatdamage][wallslide]") {
    const glm::vec3 side(1,0,0),nose(0,0,-1);
    for (bool reverse:{false,true}) {
        car_impact::History widening;
        const glm::vec3 a(-.82f,.5f,-2),b(.82f,.5f,-2);
        CHECK(widening.absorb(nose,reverse ? 12.f:6.f,a)>0);
        CHECK(widening.absorb(nose,reverse ? 6.f:12.f,b)>0);
        CHECK(widening.absorb(nose,10,{0,.5f,-2},.85f)==0);
        CHECK(widening.absorb(nose,15,{0,.5f,-2},.85f)==Catch::Approx(9.f));
        CHECK(widening.absorb(nose,14,a)==0);
        CHECK(widening.absorb(nose,14,b)==0);
    }
    car_impact::History wall;
    CHECK(wall.absorb(side,13,{1,.5f,0},1.4f)==13);
    for (float end:{-1.f,1.f})
        CHECK(wall.absorb(side,12,{.7f,.58f,end*1.5f})==0);
    CHECK(wall.absorb(nose,10,{-.85f,.5f,-2})==10);
    CHECK(wall.absorb(nose,7,{.85f,.5f,-2})==7);
    CHECK(wall.absorb(nose,6,{-.8f,.3f,-1.7f})==0);
    car_impact::History rub;
    CHECK(rub.absorb(side,10,{1,.5f,-1.6f})==10);
    for (int i=1;i<=6;++i) {
        rub.advance(.04f);
        CHECK(rub.absorb(side,9,{1,.5f,-1.6f+.54f*i})==0);
    }
    rub.advance(.07f);
    CHECK(rub.absorb(side,9,{1,.5f,1.6f})==9);
    car_impact::History post;
    CHECK(post.absorb(side,13,{1,.5f,-.6f})==13);
    CHECK(post.absorb(side,2,{1,.5f,0})==0);
    CHECK(post.absorb(side,10,{1,.5f,.6f})==10);
}

TEST_CASE("Drag along a barrier cannot become a head-on impact", "[impactfaces][wallslide]") {
    const glm::vec3 travel(1.2f,0,-44.f),along(0,0,-1),side(1,0,0);
    car_impact::Reaction wall;
    wall.consider(side,along,{.8f,.8f,-1});
    CHECK(wall.closing(travel)==0);
    wall.consider(side,glm::normalize(side+along),{.8f,.8f,-1});
    wall.consider(side,glm::normalize(side+along),{.8f,.8f,-2});
    CHECK(wall.closing(travel)==Catch::Approx(1.2f));
    const auto dent=car_impact::outline(wall.point,side,1,-2,2);
    CHECK(dent.x==1);
    CHECK(dent.y==.6f);
    CHECK(dent.z==-1.5f);
    wall.consider(along,along,{0,.6f,-2});
    CHECK(wall.closing(travel)==44);
    CHECK(wall.closing(-travel)==0);
}

TEST_CASE("A contact can run onto a new face or a new car at the same spot", "[impactfaces][wallslide]") {
    struct CornerWorld : Scene {
        glm::vec3 face{-1,0,0};
        uint32_t other=0;
        void collide(const cage_car::Car& car,std::vector<cage_car::Contact>& out) override {
            cage_car::Contact c;
            c.n=face;
            c.p=car.com();
            c.q=c.p-.02f*face;
            c.ground=false;
            c.other=other;
            out.push_back(c);
        }
    } road;
    auto model=build("jeep");
    cage_car::Car car;
    car.init(model.p,glm::mat4(1));
    auto hit=[&] {
        car.start_motion({3,0,-12},0);
        car.step(.001f,road);
        REQUIRE(car.hits().size()==1);
        const auto h=car.hits().front();
        car.hits().clear();
        return h;
    };
    CHECK(hit().fresh);
    CHECK_FALSE(hit().fresh);
    road.face={0,0,1};
    CHECK(hit().fresh);
    CHECK_FALSE(hit().fresh);
    road.other=12;
    CHECK(hit().fresh);
    car.hits().resize(64);
    road.other=13;
    car.step(.001f,road);
    CHECK(car.hits().size()==64);
    CHECK(car.hits().front().other==13);
    car.teleport(glm::mat4(1));
    CHECK(car.hits().empty());
    CHECK(hit().fresh);
    car.init(model.p,glm::mat4(1));
    CHECK(hit().fresh);
}

TEST_CASE("A sliding tyre scuffs the contacted shoulder without bending the hub", "[impactfaces][tyreimpact]") {
    cage_car::Corner left,right,tread;
    left.contact_rub(0,4000,1);
    CHECK_FALSE(left.changed());
    for (int i=0;i<10;++i) left.contact_rub(400,4000,1);
    right.contact_rub(4000,4000,-1);
    tread.contact_rub(4000,4000,0);
    CHECK(left.wear==Catch::Approx(right.wear));
    CHECK(left.wear>tread.wear);
    CHECK(left.band(2)==Catch::Approx(right.band(0)));
    CHECK(left.band(2)>left.band(0));
    CHECK(tread.band(0)==tread.band(2));
    CHECK(left.severity==0);
    CHECK(left.failures==0);
    left.wear=.995f;
    left.contact_rub(4000,4000,1);
    CHECK((left.failures&WheelHistory::burst)!=0);
    left.replace_tyre();
    CHECK_FALSE(left.changed());
}

TEST_CASE("Tread meets tread on exposed axles and spins the stationary wheel", "[softpair][tyreimpact]") {
    auto m=build("jeep");
    const float z=std::max(std::abs(m.lo.z),m.hi.z)+.4f;
    for (auto& p:m.p.d.wheel_pos) p.z=p.z<0 ? -z:z;
    Scene road;
    cage_car::Car a,b;
    a.init(m.p,glm::mat4(1));
    b.init(m.p,glm::translate(glm::mat4(1),{0,0,-2*(z+m.p.d.wheel_radius)-.03f}));
    for (int i=0;i<60;++i) { a.step(kDt,road); b.step(kDt,road); }
    a.start_motion({0,0,-8},0);
    float work=0,peakSpin=0;
    for (int i=0;i<5;++i) {
        const auto h=a.step_pair(kDt,road,b,road);
        work+=h.tyre_work;
        peakSpin=std::max(peakSpin,std::abs(b.wheel(2).spin));
    }
    CAPTURE(work,peakSpin);
    CHECK(work>1.f);
    CHECK(peakSpin>.01f);
    CHECK(a.finite());
    CHECK(b.finite());
}

TEST_CASE("Exposed tyres transfer a side strike only while attached", "[softpair][crashparts]") {
    auto model=build("jeep");
    for (auto& p:model.p.d.wheel_pos) p.x=p.x<0 ? -1.6f:1.6f;
    for (bool missing:{false,true}) {
        Scene road;
        cage_car::Car a,b;
        a.init(model.p,glm::mat4(1));
        b.init(model.p,glm::translate(glm::mat4(1),{3.2f+model.p.d.wheel_width+.03f,0,0}));
        for (int i=0;i<50;++i) { a.step(kDt,road); b.step(kDt,road); }
        if (missing) { a.wheel_off(1); a.wheel_off(3); }
        a.start_motion({3,0,0},0);
        int contacts=0;
        for (int i=0;i<6;++i) contacts+=a.step_pair(kDt,road,b,road).wheel_contacts;
        CHECK((contacts>0)==!missing);
        if (!missing) CHECK(b.velocity().x>.01f);
    }
}

TEST_CASE("An offset impact folds a bonnet and tears the grille off independently", "[car_damage][crashparts]") {
    using namespace car_damage;
    Mark m;
    m.p={.6f,.8f,-2.3f}; m.r=.4f; m.shortening=.24f;
    const glm::vec3 centre(0,.8f,-1.6f),half(.8f,.08f,.6f);
    auto lift=[&](float x,float z) { return bonnet_fold(centre+glm::vec3(x,0,z),centre,half,{m}).y; };
    CHECK(lift(.55f,0)>.16f);
    CHECK(lift(.55f,0)>lift(-.55f,0));
    CHECK(lift(.55f,.6f)<.001f);
    m.shortening=.025f;
    CHECK(lift(.55f,0)==0);
    State a,b;
    a.lost=uint16_t(1u<<kGrille);
    auto bytes=encode(a,2);
    uint8_t id=0;
    REQUIRE(decode(bytes.data(),bytes.size(),id,b));
    CHECK(b.lost==(1u<<kGrille));
    CHECK((b.lost>>kWheelBit)==0);
    CHECK(b.hp[kGrille]==0);
}

TEST_CASE("Outer sheet sections share their rest edges but crease independently", "[car_damage][crashparts]") {
    using namespace car_damage;
    Shape s;
    s.hi={1,1.5f,2.1f}; s.hull_x=1.f;
    for (int i=0;i<4;++i) s.wheel[i].z=i<2 ? -1.4f:1.4f;
    CHECK(skin_panel(s,{0,1.49f,0})==SkinPanel::Roof);
    CHECK(skin_panel(s,{-.95f,.24f,0})==SkinPanel::LeftSill);
    CHECK(skin_panel(s,{.95f,.24f,0})==SkinPanel::RightSill);
    CHECK(skin_panel(s,{-.95f,.7f,1})==SkinPanel::LeftQuarter);
    CHECK(skin_panel(s,{.95f,.7f,1})==SkinPanel::RightQuarter);
    CHECK(skin_panel(s,{-.8f,1.2f,.7f})==SkinPanel::LeftPillar);
    CHECK(skin_panel(s,{.8f,1.2f,.7f})==SkinPanel::RightPillar);
    struct V { glm::vec3 position,normal; glm::vec2 uv; };
    std::vector<V> verts;
    for (float z:{.6f,1.1f}) for (float y:{.65f,1.2f})
        verts.push_back({{.89f,y,z},{1,0,0},{y,z}});
    std::vector<uint32_t> indices={0,1,2,2,1,3};
    refine_panels(verts,indices,-2.f,2.f,true);
    const auto old=verts;
    const auto prev=indices;
    auto skins=split_skins(verts,indices,s);
    REQUIRE(verts.size()>old.size());
    REQUIRE(skins.size()==verts.size());
    for (size_t j=0;j<indices.size();++j) {
        CHECK(verts.at(indices[j]).position==old.at(prev[j]).position);
        CHECK(skins[indices[j]]==skins[indices[3*(j/3)]]);
        CHECK(glm::distance(verts[indices[j]].position,verts[indices[3*(j/3)+(j+1)%3]].position)<.073f);
    }
    Mark m; m.dir={-1,0,0}; m.dent=.17f; m.r=.6f;
    float scratch=0;
    auto press=[&](SkinPanel panel,glm::vec3 p) { return panel_relief(panel,kFixed,p,{m},scratch); };
    const float dent=press(SkinPanel::LeftQuarter,{0,0,0}).x;
    CHECK(dent<-.015f);
    CHECK(press(SkinPanel::LeftPillar,{0,0,0}).x>dent);
    CHECK(press(SkinPanel::LeftQuarter,{0,0,.235f}).x>.006f);
    CHECK(scratch>.4f);
    CHECK(press(SkinPanel::LeftQuarter,{0,0,1})==glm::vec3(0));
    m.dent=.005f;
    CHECK(press(SkinPanel::LeftQuarter,{0,0,0})==glm::vec3(0));
}

TEST_CASE("A repeat impact deepens a crease while a scrape or a hit around the corner leaves its centre", "[car_damage]") {
    using namespace car_damage;
    Cage c;
    c.stations=2;
    for (float z:{-2.f,2.f}) for (float y:{0.f,1.f}) for (float x:{-1.f,1.f})
        c.rest.push_back({x,y,z});
    State s; s.reset(c);
    Pieces pieces;
    const glm::vec3 p={.94f,.55f,-2.f};
    auto strike=[&](glm::vec3 where,glm::vec3 dir,float speed) { hit(s,pieces,where,dir,speed,6.f,1.f,false); };
    strike(p,{0,0,1},10);
    REQUIRE(s.marks.size()==1);
    const float before=s.marks.front().dent;
    strike(p,{0,0,1},10);
    REQUIRE(s.marks.size()==1);
    CHECK(s.marks.front().dent>before);
    strike(p-glm::vec3(.10f,0,0),{0,0,1},0);
    CHECK(glm::distance(s.marks.front().p,p)<1e-5f);
    strike(p,{-1,0,0},10);
    REQUIRE(s.marks.size()==2);
    CHECK(s.marks.front().dir.z>.99f);
    CHECK(s.marks.back().dir.x<-.99f);
}

TEST_CASE("The skin fades through the outer shoulder of an impact without a step", "[car_damage]") {
    car_damage::State st;
    car_damage::Mark m;
    m.r=.6f; m.dent=.15f; m.dir={0,0,1};
    st.marks.push_back(m);
    auto depth=[&](float x) {
        glm::vec3 pos,normal;
        float sc=0;
        car_damage::deform(st,{},{},{},{x,0,0},{0,0,-1},pos,normal,sc);
        return pos.z;
    };
    CHECK(depth(.6f)>.005f);
    CHECK(std::abs(depth(.6f-.0002f)-depth(.6f+.0002f))<.001f);
    CHECK(std::abs(depth(.8f))<1e-5f);
}

TEST_CASE("A panel can peel along a seam without opening an intact mesh", "[car_damage][crashparts]") {
    struct V { glm::vec3 position; };
    std::vector<V> vertices={{{-1,0,0}},{{1,0,0}},{{1,1,0}},{{-1,1,0}}};
    std::vector<uint32_t> indices={0,1,2,0,2,3};
    auto lip=car_damage::panel_seam(vertices,indices,glm::vec3(0),false);
    REQUIRE(vertices.size()==6);
    REQUIRE(lip.size()==vertices.size());
    CHECK(vertices[indices[0]].position==vertices[indices[3]].position);
    CHECK(lip[indices[0]]==-lip[indices[3]]);
}

TEST_CASE("Roadside steel retains a bend and adjoining fence fixings weaken", "[car_damage][crashparts]") {
    prop_break::Session session;
    CHECK_FALSE(session.bend_rail(2,.01f));
    REQUIRE(session.bend_rail(2,.50f));
    const auto view=session;
    CHECK_FALSE(session.bend_rail(2,.30f));
    CHECK(session.bend_rail(2,2.f));
    CHECK(session.rail(2)==.85f);
    CHECK(view.rail(2)==.50f);
    CHECK(session.rail(3)==0);
    const auto kind=prop_break::Kind::FencePanel;
    CHECK_FALSE(prop_break::car_strike(kind,1500,1.f).breaks);
    session.strain_panel(19,1600.f);
    CHECK(prop_break::car_strike(kind,1500,1.f,session.panel_strength(19)).breaks);
    session.clear();
    CHECK(session.panel_strength(19)==1);
    CHECK(session.rail(2)==0);
}

TEST_CASE("Coolant and driveline failures depend on local crush and load", "[car_hits]") {
    car_engine::RunningGear gear;
    gear.strain(.23f,.12f,.16f);
    gear.step(90,true,1,0);
    CHECK(gear.coolant==1);
    CHECK(gear.heat==0);
    CHECK(gear.power(0)==1);
    gear.strain(.45f,0,.45f);
    CHECK(gear.power(0)==0);
    CHECK(gear.power(1)==1);
    for (int i=0;i<800;++i) gear.step(.1f,true,1,0);
    CHECK(gear.coolant==0);
    CHECK(gear.heat==1);
    gear.step(30,false,0,0);
    CHECK(gear.heat<.7f);
    gear={};
    gear.strain(0,.50f,0);
    gear.step(45,true,.8f,5);
    CHECK(gear.oil==0);
    CHECK(gear.power(1)==0);
}

TEST_CASE("Rear suspension unloads during a wall squeeze", "[softpair][squeeze]") {
    const auto striker=build("jeep");
    REQUIRE(striker.real);
    for (auto kind:{"saloon","sportscar"}) {
        const auto target=build(kind);
        REQUIRE(target.real);
        for (int kmh:{30,60,100,150}) for (bool pinned:{false,true}) {
            CAPTURE(kind,kmh,pinned);
            Scene road;
            cage_car::Car a,b;
            const float z=striker.lo.z-target.hi.z-.6f;
            a.init(striker.p,glm::mat4(1));
            b.init(target.p,glm::translate(glm::mat4(1),{0,0,z}));
            road.wall=pinned;
            road.wall_p.z=z+target.lo.z-.035f;
            for (int i=0;i<90;++i) { a.step(kDt,road); b.step(kDt,road); }
            const auto back=[&] { return std::min(a.wheel(2).xf[3].y,a.wheel(3).xf[3].y); };
            const float y0=back(),pitch0=a.rotation()[2].y;
            a.start_motion({0,0,-kmh/3.6f},0);
            const float initial=a.energy()+b.energy();
            float lift=0,pitch=0,depth=0,peak=0,impulse=0,up=1;
            int air=0;
            for (int i=0;i<200;++i) {
                const auto hit=a.step_pair(kDt,road,b,road);
                REQUIRE(a.finite());
                REQUIRE(b.finite());
                if (!a.wheel(2).contact && !a.wheel(3).contact) {
                    lift=std::max(lift,back()-y0);
                    ++air;
                }
                pitch=std::max(pitch,glm::degrees(std::asin(std::clamp(a.rotation()[2].y,-1.f,1.f))-std::asin(pitch0)));
                up=std::min(up,a.rotation()[1].y);
                depth=std::max(depth,hit.penetration);
                peak=std::max(peak,(a.energy()+b.energy())/initial);
                impulse+=hit.impulse;
            }
            std::vector<glm::vec3> body;
            std::vector<float> rest;
            float dent=0;
            if (b.take_bent(body,rest))
                for (size_t j=0;j<body.size();++j) dent=std::max(dent,glm::distance(body[j],target.p.nodes[j]));
            std::printf("[squeeze] %s %d wall %d lift %.3f air %d pitch %.2f up %.3f dent %.3f depth %.3f energy %.4f impulse %.0f\n",
                        kind,kmh,int(pinned),lift,air,pitch,up,dent,depth,peak,impulse);
            CHECK(a.resets()+b.resets()==0);
            CHECK(impulse>1000);
            CHECK(peak<1.04f);
            CHECK(dent>.03f);
            CHECK(depth<.10f);
            if (!pinned || kmh==30) {
                CHECK(lift<.05f);
                CHECK(up>.95f);
            } else if (kmh>=100) {
                // Both rear tyres must unload together, with actual hub
                // clearance and nose-down pitch, not just suspension droop.
                CHECK(air>5);
                CHECK(lift>.08f);
                CHECK(pitch>5.f);
                CHECK(up>.85f);
            }
        }
    }
}

TEST_CASE("A raised rear bumper still catches a low nose on uneven ground", "[softpair][pileup]") {
    const auto striker=build("jeep"), target=build("sportscar");
    REQUIRE(striker.real);
    REQUIRE(target.real);
    for (float height:{-.32f,.32f}) {
        CAPTURE(height);
        Scene road, shoulder;
        shoulder.step_x=-100;
        shoulder.step_h=height;
        cage_car::Car a,b;
        a.init(striker.p,glm::mat4(1));
        b.init(target.p,glm::translate(glm::mat4(1),{0,height,striker.lo.z-target.hi.z-.5f}));
        for (int i=0;i<90;++i) { a.step(kDt,road); b.step(kDt,shoulder); }
        a.start_motion({0,0,-30},0);
        float depth=0,up=1,impulse=0;
        for (int i=0;i<160;++i) {
            const auto stats=a.step_pair(kDt,road,b,shoulder);
            depth=std::max(depth,stats.penetration);
            up=std::min(up,std::min(a.rotation()[1].y,b.rotation()[1].y));
            impulse+=stats.impulse;
            REQUIRE(a.finite());
            REQUIRE(b.finite());
            REQUIRE(a.com().z>b.com().z);
        }
        std::printf("[uneven] height %.2f depth %.4f up %.3f impulse %.0f\n",height,depth,up,impulse);
        CHECK(a.resets()+b.resets()==0);
        CHECK(impulse>1000);
        CHECK(depth<.10f);
        CHECK(up>.75f);
    }
}

// Opt-in wall clock probe. Excludes model loading, rendering, sound and AI.
// Never use timing as a CI assertion on a shared machine.
#include "car_impact_map.inl"
#include "car_kerb_map.inl"
#include "car_wheelhouse.inl"

TEST_CASE("Contact rays match scalar weights and order across partial batches", "[softpair][car_hits]") {
    struct Point { glm::vec2 uv; };
    Point samples[90];
    for (int i=0;i<90;++i) samples[i].uv={float(i%10-3)*.125f,float(i/10-3)*.125f};
    const glm::vec2 origin(-.125f,0.f);
    for (size_t count : {0,1,7,8,15,16,31,35,79,80,89,90}) {
        const vibe::car_contact::Rays rays(samples,count);
        for (auto e : {glm::vec2(.5f,0.f),glm::vec2(-.35f,.2f),glm::vec2(0.f,.001f)})
        for (auto f : {glm::vec2(.5f,0.f),glm::vec2(0.f,.5f),glm::vec2(-.3f,-.21f)}) {
            const float det=e.x*f.y-e.y*f.x;
            size_t expected[90], n=0, seen=0;
            glm::vec2 weights[90];
            if (std::abs(det)>=1e-6f) for (size_t i=0;i<count;++i) {
                const auto t=samples[i].uv-origin;
                const float a=(t.x*f.y-t.y*f.x)/det,d=(t.y*e.x-t.x*e.y)/det;
                if (a<0 || d<0 || a+d>1) continue;
                expected[n++]=i;
                weights[i]={a,d};
            }
            rays.triangle(origin,e.x,e.y,f.x,f.y,[&](size_t i,float a,float d) {
                REQUIRE(seen<n);
                REQUIRE(i==expected[seen]);
                REQUIRE(a==weights[i].x);
                REQUIRE(d==weights[i].y);
                ++seen;
            });
            REQUIRE(seen==n);
        }
    }
}

TEST_CASE("Swept chassis bounds retain every crossing candidate in order", "[softpair][car_hits]") {
    glm::vec3 a[36],b[36];
    for (int i=0;i<36;++i) {
        a[i]={float(i%2),float((i/2)%2),float(i/4)};
        b[i]=a[i]+glm::vec3(.2f*float(i%3),-.1f,1.f);
    }
    for (size_t n : {8,32,36}) {
        vibe::car_edge::SweptRails rails(a,b,n);
        for (int j=-3;j<=21;++j) {
            glm::vec3 lo(.5f,-.25f,j*.5f),hi(1.25f,.2f,j*.5f+.25f);
            using Pair=std::pair<size_t,size_t>;
            std::vector<Pair> expected,actual;
            auto check=[&](size_t i,size_t k) {
                const auto mn=glm::min(glm::min(a[i],a[k]),glm::min(b[i],b[k]));
                const auto mx=glm::max(glm::max(a[i],a[k]),glm::max(b[i],b[k]));
                if (!glm::any(glm::lessThan(mx,lo)) && !glm::any(glm::greaterThan(mn,hi)))
                    expected.emplace_back(i,k);
            };
            for (size_t i=0;i<n;++i) {
                if (!(i&1)) check(i,i+1);
                if (!(i&2)) check(i,i+2);
                if (i+4<n) check(i,i+4);
            }
            rails.overlaps(lo,hi,[&](size_t i,size_t k) { actual.emplace_back(i,k); });
            REQUIRE(actual==expected);
        }
    }
}

TEST_CASE("Active vehicle cost per physics tick", "[.skinbench]") {
    using Car=cage_car::Car;
    using Clock=std::chrono::steady_clock;
    const auto model=build("saloon");
    REQUIRE(model.real);
    Scene road;
    for (int count:{1,2,4,8}) {
        std::vector<double> samples,contact;
        for (int repeat=0;repeat<8;++repeat) {
            Car cars[8];
            Car* group[8];
            cage_car::World* worlds[8];
            for (int i=0;i<count;++i) {
                group[i]=&cars[i];
                worlds[i]=&road;
                const float z=i*(model.lo.z-model.hi.z-.10f);
                cars[i].init(model.p,glm::translate(glm::mat4(1),{0,0,z}));
                for (int t=0;t<60;++t) cars[i].step(kDt,road);
            }
            cars[0].start_motion({0,0,-24},0);
            for (int tick=0;tick<120;++tick) {
                const auto t=Clock::now();
                bool touching=false;
                if (count==1) cars[0].step(kDt,road);
                else {
                    const auto hit=Car::step_group(kDt,group,worlds,count);
                    for (int i=1;i<count;++i) touching|=hit.edge[i-1][i].contacts>0;
                }
                const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
                if (repeat) {
                    samples.push_back(ms);
                    if (touching) contact.push_back(ms);
                }
            }
            REQUIRE(cars[count-1].finite());
        }
        if (count>1) REQUIRE_FALSE(contact.empty());
        auto report=[&](std::vector<double>& times,const char* phase) {
            if (times.empty()) return;
            std::sort(times.begin(),times.end());
            double total=0;
            for (double t:times) total+=t;
            std::printf("[skinbench] cars %d %s ticks %zu mean %.4f median %.4f p95 %.4f p99 %.4f ms\n",
                count,phase,times.size(),total/times.size(),times[times.size()/2],
                times[times.size()*95/100],times[times.size()*99/100]);
        };
        report(samples,"all");
        report(contact,"contact");
    }
}

#include "engine/crash_budget.h"
TEST_CASE("Hanging hinges accumulate work and a moving cradle follows its crushed bay","[crashparts][pileup]") {
    CHECK(car_flap::hinge_wear(.25f,7,30,.016f)==0);
    CHECK(car_flap::hinge_wear(.08f,0,30,.016f)==0);
    CHECK(car_flap::hinge_wear(.08f,7,0,.016f)==0);
    CHECK(car_flap::hinge_wear(.08f,4,30,.02f)==Catch::Approx(2*car_flap::hinge_wear(.08f,-4,-30,.01f)));
    CHECK(car_flap::hinge_wear(.08f,4,30,.02f)>0);
    CHECK(car_flap::air_push(35,0)==0);
    CHECK(car_flap::air_push(25,.2f)<0);
    CHECK(car_flap::air_push(-25,.2f)==-car_flap::air_push(25,.2f));
    car_damage::Cage c;
    c.rest.resize(16,glm::vec3(0));
    c.pos=c.rest;
    for (bool rear:{false,true}) {
        const glm::vec3 zero(0), extent(1);
        c.pos=c.rest;
        CHECK(car_damage::cradle_shift(c,rear,zero,zero,extent)==zero);
        const int end=rear ? 12:0;
        c.pos[end].z=c.pos[end+1].z=rear ? -.52f:.52f;
        const auto d=car_damage::cradle_shift(c,rear,zero,zero,extent);
        CHECK(d.y<0);
        CHECK(d.z*(rear ? -1.f:1.f)>.08f);
        CHECK(car_damage::cradle_shift(c,rear,{1,0,0},zero,extent)==zero);
    }
}

TEST_CASE("A stalled tick pauses promotion without evicting an active cage","[softpair][pileup]") {
    vibe::CrashBudget b;
    for (size_t n=4;n<8;++n) {
        b.sample(n,8,.6,kDt);
        CHECK(b.slots==n+1);
    }
    b.sample(7,8,7.,kDt);
    CHECK(b.slots==7);
    for (int i=0;i<30;++i) b.sample(7,8,.6,kDt);
    CHECK(b.slots==8);
    b.sample(1,8,.15,kDt);
    CHECK(b.slots==4);
}

TEST_CASE("Exposed tread strikes the lower floor and the upper skin independently","[softpair][tyreimpact]") {
    glm::vec3 x[8];
    for (int i=0;i<8;++i) x[i]={i%2 ? 1.f:-1.f,(i&2) ? 1.5f:.5f,i<4 ? -1.f:1.f};
    for (float sign:{-1.f,1.f}) {
        car_response::TyreSurface wheel{{0,1.f+.77f*sign,0},{1,0,0},.30f,.11f};
        auto h=wheel.against(x,8,glm::mat3(1));
        CHECK(h.depth==Catch::Approx(.03f).margin(.001));
        CHECK(h.normal.y*sign<-.99f);
        wheel.hub.y+=.05f*sign;
        CHECK(wheel.against(x,8,glm::mat3(1)).depth==0);
    }
}

// Independent drivers can see simultaneous queues. Exercise every real
// chassis at full resolution offline. A client only pays for its own group.
TEST_CASE("Simultaneous rear impacts in independent queues of five and six cars","[.trafficstress]") {
    using Car=cage_car::Car;
    auto model=build("saloon");
    REQUIRE(model.real);
    Scene road;
    for (int count:{10,20,30}) {
        const int size=count==30 ? 6:5;
        std::vector<Car> cars(count);
        std::vector<float> impulse(count);
        std::vector<double> cost;
        double initial=0,peak=0;
        float depth=0;
        CAPTURE(count);
        for (int i=0;i<count;++i) {
            const float length=model.hi.z-model.lo.z;
            auto at=glm::vec3(12.f*(i/size),0,-(length+.10f)*(i%size));
            auto& car=cars[i];
            car.init(model.p,glm::translate(glm::mat4(1),at));
            for (int k=0;k<60;++k) car.step(kDt,road);
            if (i%size==0) car.start_motion({0,0,-(20.f+2.f*(i/size))},0);
            initial+=car.energy();
        }
        for (int tick=0;tick<240;++tick) {
            const auto start=std::chrono::steady_clock::now();
            for (int i=0;i<count;i+=size) {
                Car* group[Car::kMaxGroup]{};
                cage_car::World* worlds[Car::kMaxGroup]{};
                for (int j=0;j<size;++j) { group[j]=&cars[i+j]; worlds[j]=&road; }
                auto result=Car::step_group(kDt,group,worlds,size);
                for (int j=1;j<size;++j) {
                    const auto& edge=result.edge[j-1][j];
                    impulse[i+j]+=edge.impulse;
                    depth=std::max(depth,edge.penetration);
                }
            }
            cost.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
            double energy=0;
            for (int i=0;i<count;++i) {
                REQUIRE(cars[i].finite());
                energy+=cars[i].energy();
                if (i%size) REQUIRE(cars[i-1].com().z>cars[i].com().z);
            }
            peak=std::max(peak,energy/initial);
        }
        int engaged=0;
        for (int i=0;i<count;++i) {
            REQUIRE(cars[i].resets()==0);
            if (i%size) { CHECK(impulse[i]>100); engaged+=impulse[i]>100; }
        }
        std::sort(cost.begin(),cost.end());
        std::printf("[queues] cars %d groups %d loaded links %d depth %.4f energy %.5f sum p95 %.3f ms\n",
            count,count/size,engaged,depth,peak,cost[size_t(.95*cost.size())]);
        CHECK(depth<.10f);
        CHECK(peak<1.04);
    }
}

TEST_CASE("Eight cars transmit a shunt down the queue", "[softpair][pileup]") {
    using Car=cage_car::Car;
    Scene scene;
    const auto model=build("saloon");
    REQUIRE(model.real);
    Car cars[8];
    Car* group[8];
    cage_car::World* worlds[8];
    for (int i=0;i<8;++i) {
        group[i]=&cars[i];
        worlds[i]=&scene;
        float z=i*(model.lo.z-model.hi.z-.10f);
        cars[i].init(model.p,glm::translate(glm::mat4(1),{0,0,z}));
        for (int t=0;t<60;++t) cars[i].step(kDt,scene);
    }
    cars[0].start_motion({0,0,-24},0);
    float impulse[7]{}, peak=0, depth=0;
    for (int tick=0;tick<240;++tick) {
        const auto contacts=Car::step_group(kDt,group,worlds,8);
        float speed2=0;
        for (int i=0;i<8;++i) {
            REQUIRE(cars[i].finite());
            auto v=cars[i].velocity();
            speed2+=glm::dot(v,v);
            CHECK(cars[i].rotation()[1].y>.8f);
            if (i==7) continue;
            REQUIRE(cars[i].com().z>cars[i+1].com().z);
            impulse[i]+=contacts.edge[i][i+1].impulse;
            depth=std::max(depth,contacts.edge[i][i+1].penetration);
        }
        peak=std::max(peak,speed2/(24*24));
    }
    std::printf("[eight] depth %.4f energy %.4f last impulse %.1f\n",depth,peak,impulse[6]);
    for (auto& car:cars) CHECK(car.resets()==0);
    for (float j:impulse) CHECK(j>100);
    CHECK(peak<1.03f);
    CHECK(depth<.10f);
}

TEST_CASE("Group stepping keeps uninvolved cars independent and rejects duplicate participants", "[softpair][pileup]") {
    using Car=cage_car::Car;
    const auto model=build("jeep");
    Car a,b,c,control;
    Scene scene;
    a.init(model.p,glm::mat4(1));
    b.init(model.p,glm::translate(glm::mat4(1),{0,0,-5}));
    const auto pose=glm::translate(glm::mat4(1),{4,0,0});
    c.init(model.p,pose); control.init(model.p,pose);
    a.start_motion({0,0,-20},0);
    c.start_motion({0,0,-10},0); control.start_motion({0,0,-10},0);
    Car* group[]{&a,&b,&c};
    cage_car::World* worlds[]{&scene,&scene,&scene};
    float impulse=0;
    for (int t=0;t<80;++t) {
        const auto result=Car::step_group(kDt,group,worlds,3);
        control.step(kDt,scene);
        impulse+=result.edge[0][1].impulse;
        CHECK(result.edge[0][2].contacts+result.edge[1][2].contacts==0);
        CHECK(glm::distance(control.com(),c.com())<0.001f);
    }
    CHECK(impulse>1000);
    group[2]=&a;
    const auto before=a.com();
    Car::step_group(kDt,group,worlds,3);
    CHECK(glm::distance(before,a.com())==0.0f);
}

TEST_CASE("Crossing traffic absorbs a side or oblique impact on both chassis", "[softpair][crossing]") {
    const auto striker=build("jeep");
    for (const auto& kind : tuned_fleet()) {
        const auto target=build(kind.dir,0,&kind);
        REQUIRE(target.real);
        for (float angle : {60.0f,90.0f,120.0f}) {
            CAPTURE(kind.dir,angle);
            Scene scene;
            cage_car::Car a,b;
            a.init(striker.p,glm::mat4(1));
            const auto rot=glm::rotate(glm::mat4(1),glm::radians(angle),glm::vec3(0,1,0));
            const glm::vec3 traffic=angle==90 ? glm::vec3(0) : -glm::vec3(rot[2])*9.0f;
            // Aim at the middle of the crossing vehicle, allowing it to
            // travel while the striker approaches the intersection.
            constexpr float speed=22.0f, time=0.28f;
            const auto center=glm::vec3(0,0,-speed*time)-traffic*time;
            b.init(target.p,glm::translate(glm::mat4(1),center)*rot);
            for (int i=0;i<60;++i) { a.step(kDt,scene); b.step(kDt,scene); }
            const glm::vec3 incoming(0,0,-speed);
            a.start_motion(incoming,0);
            b.start_motion(traffic,0);
            const float initial=glm::length(incoming-traffic);
            float peak=0,depth=0,up=1,impulse=0,correction=0;
            for (int i=0;i<180;++i) {
                const auto s=a.step_pair(kDt,scene,b,scene);
                depth=std::max(depth,s.penetration);
                correction+=s.correction;
                impulse+=s.impulse;
                peak=std::max(peak,glm::length(a.velocity()-b.velocity())/initial);
                up=std::min(up,std::min(a.rotation()[1].y,b.rotation()[1].y));
                REQUIRE(a.finite()); REQUIRE(b.finite());
            }
            if (angle==90.0f) {
                std::vector<glm::vec3> shape;
                std::vector<float> rest;
                float inward=0.0f;
                if (b.take_bent(shape,rest))
                    for (size_t j=0;j<shape.size();++j)
                        if (target.p.nodes[j].x<0)
                            inward=std::max(inward,shape[j].x-target.p.nodes[j].x);
                // The two reference bodies previously let the nose take
                // nearly all the crush, even in a direct door strike.
                if (std::string(kind.dir)=="sportscar" || std::string(kind.dir)=="saloon")
                    CHECK(inward>0.04f);
                std::printf("[door] %s inward %.4f m\n",kind.dir,inward);
            }
            std::printf("[crossing] %s %.0f depth %.3f correction %.3f peak %.3f up %.3f impulse %.0f\n",
                        kind.dir,angle,depth,correction,peak,up,impulse);
            CHECK(a.resets()+b.resets()==0);
            CHECK(impulse>1000);
            CHECK(depth<0.065f);
            CHECK(peak<1.05f);
            CHECK(up>0.75f);
        }
    }
}


TEST_CASE("A loaded sheet rings down and leaves the chassis mass unchanged", "[softpair][skinwork]") {
    car_skin::Skin skin;
    const size_t face[]={0,2,6};
    const auto p=car_skin::locate(face,{.6f,.15f,.25f},8);
    REQUIRE(skin.active.empty());
    REQUIRE(skin.modes.empty());
    skin.compress(p,8,100.f);
    const float dent=skin.sample(p);
    skin.excite(p,1500.f,.02f);
    const float initial=skin.energy();
    REQUIRE(initial>0);
    CHECK(initial<=.020001f);
    const float pointMass=1500.f/float(skin.depth.size());
    const float sheet=pointMass*car_skin::Skin::fraction;
    const float support=pointMass-sheet;
    CHECK(skin.reduced==Catch::Approx(sheet*support/pointMass));
    float outward=0,inward=0,previous=initial;
    size_t moving=skin.active.size();
    bool propagated=false;
    for (int i=0;i<1440;++i) {
        skin.advance(1.f/1440.f);
        const float e=skin.energy();
        REQUIRE(e<=previous+1e-7f);
        previous=e;
        propagated|=skin.active.size()>moving;
        outward=std::min(outward,skin.flex(p));
        inward=std::max(inward,skin.flex(p));
    }
    CHECK(propagated);
    CHECK(inward>.0001f);
    CHECK(outward<0.f);
    CHECK(skin.active.empty());
    CHECK(skin.energy()==0);
    CHECK(skin.sample(p)==dent);
}

TEST_CASE("Material points share a sheet seam and spend only the contact work", "[softpair][skinwork]") {
    const size_t left[]={0,2,6}, right[]={1,3,7}, roof[]={2,3,7}, end[]={0,1,3}, floor[]={0,1,5};
    const auto a=car_skin::locate(left,{.5f,.125f,.375f},8);
    const auto b=car_skin::locate(right,{.5f,.125f,.375f},8);
    const auto edge=car_skin::locate(left,{0,.5f,.5f},8);
    const size_t roofLeft[]={2,6,7};
    const auto shared=car_skin::locate(roofLeft,{.5f,.5f,0},8);
    CHECK(car_skin::locate(left,{1,0,0},8).travel==0);
    CHECK(car_skin::locate(floor,{.25f,.25f,.5f},8).travel==0);
    CHECK(car_skin::locate(end,{.5f,0,.5f},8).travel>0);
    CHECK(car_skin::locate(roof,{.5f,.25f,.25f},8).travel>0);
    car_skin::Skin skin;
    CHECK(skin.compress(a,8,0)==0);
    CHECK(skin.depth.empty());
    const float d=skin.compress(a,8,48);
    REQUIRE(d>0);
    float work=0;
    for (float x:skin.depth) work+=x*12000.f;
    CHECK(work==Catch::Approx(48).margin(.001));
    CHECK(skin.sample(b)==0);
    CHECK(skin.compress(a,8,-100)==0);
    CHECK(skin.sample(a)==d);
    for (int i=0;i<100;++i) skin.compress(a,8,400);
    CHECK(skin.sample(a)==Catch::Approx(a.travel));
    CHECK(skin.compress(a,8,10)==0);
    REQUIRE(skin.compress(edge,8,100)>0);
    CHECK(skin.sample(shared)==Catch::Approx(skin.sample(edge)));
}

TEST_CASE("A real side impact records local depressions on both bodies until repair", "[softpair][skinwork]") {
    const auto striker=build("jeep"),target=build("saloon");
    REQUIRE(striker.real);
    REQUIRE(target.real);
    Scene road;
    cage_car::Car a,b;
    a.init(striker.p,glm::mat4(1));
    b.init(target.p,glm::rotate(glm::translate(glm::mat4(1),{0,0,-6.16f}),glm::radians(90.f),glm::vec3(0,1,0)));
    for (int i=0;i<60;++i) {a.step(kDt,road);b.step(kDt,road);}
    a.start_motion({0,0,-22},0);
    car_damage::State paint[2];
    float vibration[2]{};
    float peak[2]{};
    for (int i=0;i<130;++i) {
        a.step_pair(kDt,road,b,road);
        for (int j=0;j<2;++j) {
            const auto& skin=(j==0?a:b).skin();
            vibration[j]=std::max(vibration[j],skin.energy());
            REQUIRE(skin.fresh.size()<=6);
            car_damage::skin_marks(paint[j],skin.fresh);
            CHECK_FALSE(car_damage::skin_marks(paint[j],skin.fresh));
            if (skin.depth.empty()) continue;
            const float m=*std::max_element(skin.depth.begin(),skin.depth.end());
            REQUIRE(m>=peak[j]);
            REQUIRE(m<=.01801f);
            peak[j]=m;
        }
    }
    for (int j=0;j<2;++j) {
        CAPTURE(j,peak[j]);
        CHECK(vibration[j]>0);
        CHECK(peak[j]>.002f);
        CHECK(paint[j].marks.size()>=2);
        CHECK(paint[j].marks.size()<=car_damage::kMaxMarks/2);
    }
    b.init(target.p,glm::mat4(1));
    CHECK(b.skin().active.empty());
    CHECK(b.skin().depth.empty());
    CHECK(b.skin().fresh.empty());
}

TEST_CASE("Corner damage, thermal fade and moving panel entry", "[softpair][crashparts]") {
    cage_car::Corner c;
    for (int i=0;i<600;++i) c.advance(kDt,0,3500,60,false);
    CHECK(c.tread==24);
    CHECK(c.traction()==1);
    for (int i=0;i<1200;++i) c.advance(kDt,2000,3500,12,false);
    CHECK(c.tread>150);
    CHECK(c.wear>0);
    CHECK(c.traction()<1);
    const float hot=c.tread;
    c.strain({.4f,0,0},.32f);
    CHECK(c.tie==1);
    CHECK(c.spring==0);
    for (int i=0;i<120;++i) {
        c.caster(kDt,4,10);
        c.advance(kDt,0,3500,40,false);
    }
    CHECK(c.toe>.2f);
    CHECK(c.pressure==0);
    CHECK(c.tread<hot);
    car_damage::PanelContact sweep;
    CHECK(sweep.test({-4,0,0},{6,0,0},{0,0,0},glm::vec3(1),0));
    CHECK(sweep.time==Catch::Approx(.3f));
    CHECK(sweep.normal.x==-1);
    CHECK_FALSE(sweep.test({0,0,0},{6,0,0},{0,0,0},glm::vec3(1),0));
    CHECK_FALSE(sweep.test({-4,2,0},{6,2,0},{0,0,0},glm::vec3(1),0));
}

TEST_CASE("Body sheet stays welded and buckles under compression", "[softpair][crashparts]") {
    car_damage::Cage c;
    c.pos=c.rest=build("jeep").p.nodes;
    c.stations=int(c.pos.size()/4);
    car_damage::Sheet s;
    s.solve(c);
    REQUIRE(s.point.size()==551);
    for (auto& p:s.point) REQUIRE(glm::distance(p.x,p.rest)<.0001f);
    for (int i=0;i<4;++i) c.pos[i].z=glm::mix(c.rest[i].z,c.rest[i+4].z,.53f);
    s.solve(c);
    float fold=0;
    for (auto& p:s.point) {
        if (p.weld) CHECK(glm::distance(p.x,p.support)<.0001f);
        fold=std::max(fold,glm::distance(p.x,p.support));
    }
    CHECK(fold>.005f);
    c.pos[0].x-=.9f;
    s.solve(c);
    CHECK(s.torn>0);
}

// Run from the repository root with vibe_tests "[crashlab]". The offline
// viewer embeds integer millimetres so captures can be shared as one file.
TEST_CASE("Ordered fleet crash replay matrix", "[.crashlab]") {
    const auto fleet=tuned_fleet();
    std::vector<Built> models;
    std::ifstream page("tools/dev/crash_lab.html");
    REQUIRE(page.good());
    std::filesystem::create_directories("build/trshot");
    std::ofstream out("build/trshot/crashlab.html");
    REQUIRE(out.good());
    out<<page.rdbuf()<<"\n<script>start([";
    for (const auto& k:fleet) {
        models.push_back(build(k.dir,0,&k));
        REQUIRE(models.back().real);
        out<<"'"<<k.dir<<"',";
    }
    out<<"],[\n";
    int bentPairs=0,bentWheels=0,validated=0;
    float worstDepth=0,mostEnergy=0;
    float maxShift=0;
    for (size_t u=0;u<fleet.size();++u) for (size_t v=0;v<fleet.size();++v) {
        const auto& A=models[u]; const auto& B=models[v];
        Scene road;
        cage_car::Car a,b;
        a.init(A.p,glm::mat4(1));
        auto pose=glm::translate(glm::mat4(1),{.10f,0,A.lo.z+B.lo.z-.8f});
        b.init(B.p,glm::rotate(pose,3.14159265f,glm::vec3(0,1,0)));
        for (int i=0;i<60;++i) { a.step(kDt,road); b.step(kDt,road); }
        a.start_motion({0,0,-42},0); b.start_motion({0,0,28},0);
        const float initial=a.energy()+b.energy();
        float depth=0,peak=0,rebound=0,impulse=0,fold=0;
        bool valid=true;
        // Sparse changes in millimetres. Each frame can be reconstructed
        // independently by replaying the changes up to the scrub position.
        std::ostringstream pressure;
        net::CrashAuthority host;
        int confirmed=0;
        auto sample_driver=[&](int side,auto& car,const Built& model,double ms) {
            net::CarState state;
            state.flags=net::kCarDriven;
            state.key=uint16_t(side+1); state.car=uint8_t(side);
            auto P=car.pose();
            auto q=glm::quat_cast(glm::mat3(P));
            for (int k=0;k<3;++k) {
                state.p[k]=P[3][k]; state.w[k]=car.angular_velocity()[k];
                state.v[k]=car.velocity()[k];
            }
            for (int k=0;k<4;++k) state.q[k]=q[k];
            const auto half=.5f*(model.hi-model.lo);
            host.record(side+1,ms,net::unpack_car(net::pack_car(state)),ms+55);
            host.geometry(state.key,{model.p.d.mass,half.x,half.z,.5f*(model.hi.z+model.lo.z),model.lo.y,model.hi.y});
        };
        std::vector<int> lastDepth[2];
        int loaded[2]{};
        out<<"{frames:[";
        for (int i=0;i<=84;++i) {
            if (i) {
                const auto hit=a.step_pair(kDt,road,b,road);
                valid=a.finite() && b.finite() && std::isfinite(a.energy()+b.energy());
                if (!valid) break;
                depth=std::max(depth,hit.penetration);
                peak=std::max(peak,(a.energy()+b.energy())/initial);
                rebound=std::max(rebound,a.velocity().z-b.velocity().z);
                impulse+=hit.impulse;
            }
            if (i%4==0) {
                const double ms=i*1000./120.;
                sample_driver(0,a,A,ms);
                sample_driver(1,b,B,ms);
                host.update(ms+55,[&](const net::CrashDecision& d) {
                    if (d.closing>0) ++confirmed;
                });
            }
            if (i%3) continue;
            out<<"[";
            for (auto* car:{&a,&b}) {
                car_damage::Cage c;
                c.rest=(car==&a ? A:B).p.nodes;
                c.stations=int(c.rest.size()/4);
                c.pos=car->nodes_world();
                for (auto p:c.pos) for (int k=0;k<3;++k) out<<std::lround(1000*p[k])<<',';
                const int side=car==&a ? 0:1;
                const auto& skin=car->skin().depth;
                auto& last=lastDepth[side];
                last.resize(skin.size());
                for (size_t k=0;k<skin.size();++k) {
                    const float d=skin[k];
                    if (!std::isfinite(d) || d<0 || d>.01801f) {valid=false;continue;}
                    const int mm=int(std::lround(1000*d));
                    if (mm==last[k]) continue;
                    if (!last[k]) ++loaded[side];
                    last[k]=mm;
                    pressure<<'['<<i/3<<','<<side<<','<<k<<','<<mm<<"],";
                }
                for (auto& p:c.pos) p=glm::transpose(car->rotation())*(p-car->com());
                car_damage::Sheet s;
                s.solve(c);
                for (const auto& p:s.point) {
                    const float offset=glm::distance(p.x,p.support);
                    if (!std::isfinite(offset)) valid=false;
                    else fold=std::max(fold,offset);
                }
                valid=valid && !s.point.empty();
            }
            out<<"],";
            if (!valid) break;
        }
        const bool ok=valid && loaded[0]>0 && loaded[1]>0 && a.resets()+b.resets()==0 && impulse>0 && peak<1.05f &&
            depth<.10f && rebound<24.5f && fold<=.0651f;
        out<<"],pressure:["<<pressure.str()<<"],depth:"<<depth<<",peak:"<<peak<<",rebound:"<<rebound<<",fold:"<<fold<<",ok:"<<int(ok)<<"},\n";
        std::printf("[lab] %s %s depth %.4f peak %.4f rebound %.2f sheet %.4f ok %d\n",
            fleet[u].dir,fleet[v].dir,depth,peak,rebound,fold,int(ok));
        bool bent=false;
        for (auto* car:{&a,&b}) for (int w=0;w<4;++w) {
            const auto& c=car->corner(w);
            const float shift=glm::length(cage_car::hub_shift(c.bend,car->params().d.wheel_radius));
            REQUIRE(std::isfinite(shift));
            CHECK(shift<=.3001f*car->params().d.wheel_radius);
            if (shift>.005f) { ++bentWheels; bent=true; }
            maxShift=std::max(shift,maxShift);
        }
        if (bent) ++bentPairs;
        if (confirmed==1) ++validated;
        worstDepth=std::max(depth,worstDepth); mostEnergy=std::max(peak,mostEnergy);
        CAPTURE(u,v,depth,peak,rebound,fold);
        CHECK(confirmed==1);
        CHECK(loaded[0]>0);
        CHECK(loaded[1]>0);
        CHECK(ok);
    }
    std::printf("[fleet host] %d of %zu single decisions, worst depth %.5f, peak energy ratio %.5f\n",validated,fleet.size()*fleet.size(),worstDepth,mostEnergy);
    std::printf("[hubs] more than 5 mm of travel in %d wheels across %d pairs, max %.4f m\n",
                bentWheels,bentPairs,maxShift);
    out<<"]);</script></body></html>\n";
    out.flush();
    CHECK(out.good());
}

TEST_CASE("Extreme closing speeds keep both chassis finite and dissipate energy", "[extreme][softpair]") {
    const auto striker=build("jeep");
    for (const auto& kind:tuned_fleet()) {
        const auto target=build(kind.dir,0,&kind);
        REQUIRE(target.real);
        for (const auto& run: {glm::vec3(70,0,120),glm::vec3(95,.25f,60),glm::vec3(120,0,30)}) {
            const float speed=run.x,dt=1.f/run.z;
            CAPTURE(kind.dir,speed,dt);
            Scene road;
            cage_car::Car a,b;
            a.init(striker.p,glm::mat4(1));
            const auto pose=glm::translate(glm::mat4(1),{run.y,0,striker.lo.z+target.lo.z-.8f});
            b.init(target.p,glm::rotate(pose,3.14159265f,glm::vec3(0,1,0)));
            for (int i=0;i<60;++i) { a.step(kDt,road); b.step(kDt,road); }
            a.start_motion({0,0,-.6f*speed},0);
            b.start_motion({0,0,.4f*speed},0);
            const float energy=a.energy()+b.energy();
            float gap=100,peak=0,depth=0,release=0,up=1,impulse=0;
            for (int i=0;i<int(run.z);++i) {
                const auto hit=a.step_pair(dt,road,b,road);
                REQUIRE(a.finite());
                REQUIRE(b.finite());
                peak=std::max(peak,(a.energy()+b.energy())/energy);
                depth=std::max(depth,hit.penetration);
                gap=std::min(gap,a.com().z-b.com().z);
                release=std::max(release,a.velocity().z-b.velocity().z);
                up=std::min(up,std::min(a.rotation()[1].y,b.rotation()[1].y));
                impulse+=hit.impulse;
            }
            std::printf("[extreme] %s %.0f gap %.3f depth %.4f energy %.4f rebound %.2f up %.3f resets %d\n",
                        kind.dir,speed,gap,depth,peak,release,up,a.resets()+b.resets());
            CHECK(impulse>0);
            CHECK(a.resets()+b.resets()==0);
            CHECK(peak<1.05f);
            CHECK(depth<.10f);
            CHECK(release<.35f*speed);
            CHECK(gap>1.6f);
        }
    }
}

TEST_CASE("Full frontal impacts keep the cabins apart and dissipate closing speed", "[softpair][headon]") {
    const auto striker=build("jeep");
    for (const auto& kind : tuned_fleet()) {
        const auto model=kind.dir;
        const auto target=build(model,0,&kind);
        REQUIRE(target.real);
        for (const float closing:{25.0f,40.0f,55.0f}) {
            CAPTURE(model,closing);
            Scene scene;
            cage_car::Car a,b;
            a.init(striker.p,glm::mat4(1));
            const auto pose=glm::translate(glm::mat4(1),{0,0,striker.lo.z+target.lo.z-0.8f});
            b.init(target.p,glm::rotate(pose,3.14159265f,glm::vec3(0,1,0)));
            for (int i=0;i<60;++i) {a.step(kDt,scene); b.step(kDt,scene);}
            const float lead=closing>25 ? closing*0.4f:0;
            a.start_motion({0,0,lead-closing},0);
            b.start_motion({0,0,lead},0);
            float gap=100,depth=0,peak=0,rebound=0,up=1,drift=0;
            const float reduced=striker.p.d.mass*target.p.d.mass/(striker.p.d.mass+target.p.d.mass);
            const float energy0=0.5f*reduced*closing*closing;
            float delta=0;
            for (int i=0;i<180;++i) {
                const auto s=a.step_pair(kDt,scene,b,scene);
                drift+=s.correction;
                gap=std::min(gap,a.com().z-b.com().z);
                depth=std::max(depth,s.penetration);
                const auto v=a.velocity()-b.velocity();
                rebound=std::max(rebound,v.z);
                peak=std::max(peak,glm::length(v));
                delta=std::max(delta,0.5f*reduced*glm::dot(v,v)-energy0);
                up=std::min(up,std::min(a.rotation()[1].y,b.rotation()[1].y));
                REQUIRE(a.finite()); REQUIRE(b.finite());
            }
            std::printf("[frontal] %s %.0f closing gap %.2f depth %.3f peak %.2f rebound %.2f up %.3f drift %.3f\n",
                        model,closing,gap,depth,peak,rebound,up,drift);
            CHECK(a.resets()+b.resets()==0);
            CHECK(gap>1.6f);
            CHECK(depth<0.10f);
            CHECK(depth>0.0f);
            CHECK(delta<0.05f*energy0);
            CHECK(rebound<0.35f*closing);
            CHECK(up>0.8f);
        }
    }
}

TEST_CASE("Every fleet structure resists collapse without pushing a resting dent open", "[softfleet][fleetstructure]") {
    const auto models=tuned_fleet();
    REQUIRE(models.size()==std::size(car_structure::fleet));
    for (const auto& model:models) {
        CAPTURE(model.dir);
        const auto m=build(model.dir,0,&model);
        const auto& profile=m.p.d.structure;
        REQUIRE(profile.model==std::string_view(model.dir));
        const auto webs=car_structure::reinforcements(profile,m.p.nodes,m.p.nodes.size());
        int web[8]{};
        for (const auto& stay:webs) {
            ++web[int(stay.kind)];
            CHECK(stay.gauge>0.f);
            CHECK(stay.original==glm::distance(m.p.nodes.at(stay.a),m.p.nodes.at(stay.b)));
        }
        using Stay=car_structure::Stay;
        CHECK(web[Stay::Firewall]==4);
        CHECK(web[Stay::Tower]==4);
        CHECK(web[Stay::Tunnel]>=2);
        CHECK(web[Stay::Roof]==((profile.model=="apex8" || profile.model=="roadster" || profile.model=="luma") ? 0:2));
        CHECK((web[Stay::Door]>0)==(profile.model!="apex8"));
        float mass=0;
        const auto n=m.p.nodes.size()/4;
        for (size_t s=0;s<n;++s) mass+=car_structure::station_mass(profile,s,n);
        CHECK(mass==Catch::Approx(float(n)));
        CHECK(car_structure::station_mass(profile,profile.aft ? n-2:1,n)>1.f);
        const auto links=car_structure::build(profile,m.p.nodes,m.p.nodes.size());
        int types[4]{};
        for (auto link:links) {
            ++types[int(link.kind)];
            auto a=m.p.nodes.at(link.a), b=m.p.nodes.at(link.b);
            const auto delta=b-a;
            CHECK(car_structure::limit(link,delta,a,b,.5f,1.f,.5f)==0.f);
            b=a+glm::normalize(delta)*(.8f*link.span);
            const auto massCenter=2.f*a+b;
            CHECK(car_structure::limit(link,b-a,a,b,.5f,1.f,.5f)==0.f);
            CHECK(car_structure::limit(link,delta,a,b,.5f,1.f,.5f)>0.f);
            CHECK(glm::length(2.f*a+b-massCenter)<1e-5f);
            CHECK(glm::distance(a,b)<=link.span+1e-5f);
        }
        for (auto n:types) CHECK(n>0);
    }
}

TEST_CASE("An isolated contact on a wall cannot masquerade as a pole", "[fleetnext][wallslide]") {
    cage_car::Contact wall,post,rail;
    wall.obstacle({.10f,2,18},ObstacleMaterial::Concrete);
    post.obstacle({.12f,2,.12f},ObstacleMaterial::Timber);
    rail.obstacle({.20f,.46f,1},ObstacleMaterial::Steel);
    CHECK(post.post==1);
    CHECK(wall.post==0);
    CHECK(rail.post==0);
    CHECK(rail.friction<wall.friction);
    CHECK(wall.friction<post.friction);
    CHECK(post.load<rail.load);
    CHECK(rail.load<wall.load);
}

TEST_CASE("Fleet roof drops and narrow post strikes survive a second impact", "[softfleet][fleetstructure]") {
    struct Post:Scene {
        glm::vec3 center{};
        void collide(const cage_car::Car& car,std::vector<cage_car::Contact>& out) override {
            Scene::collide(car,out);
            for (auto p:car.contact_points_world()) {
                auto d=p-center;
                d.y=0;
                const float r=glm::length(d);
                if (r>.24f || r<1e-6f) continue;
                cage_car::Contact c;
                c.p=p; c.n=d/r; c.q=p+c.n*(.21f-r);
                c.obstacle({.21f,2,.21f},ObstacleMaterial::Steel);
                out.push_back(c);
            }
        }
    };
    for (const auto& model:tuned_fleet()) {
        const auto m=build(model.dir,0,&model);
        for (bool roof:{false,true}) {
            CAPTURE(model.dir,roof);
            Post scene;
            scene.center=roof ? glm::vec3(1000):glm::vec3(m.p.nodes[0].x,0,m.lo.z-1.6f);
            cage_car::Car car;
            auto pose=glm::mat4(1);
            if (roof) pose=glm::rotate(glm::translate(pose,{0,m.hi.y+.45f,0}),3.14159265f,glm::vec3(0,0,1));
            car.init(m.p,pose);
            car.start_motion(roof ? glm::vec3(0,-10,0):glm::vec3(0,0,-23),0);
            float peak=0;
            for (int i=0;i<94;++i) {
                car.step(kDt,scene);
                REQUIRE(car.finite());
                peak=std::max(peak,glm::length(car.velocity()));
            }
            CHECK(peak<(roof ? 15.f:26.f));
            if (roof) {
                const auto& dents=car.panels().record();
                CHECK(car_lattice::valid(dents));
                int top=0, floor=0;
                for (auto r:dents) if (r.mm && r.node<128) {
                    const int face=(r.node%car_lattice::width)/4;
                    if (face==1) top=std::max(top,int(r.mm));
                    if (face==3) floor=std::max(floor,int(r.mm));
                }
                CAPTURE(top,floor);
                CHECK(top>0);
                CHECK(floor==0);
            }
            std::vector<glm::vec3> local;
            std::vector<float> rest;
            REQUIRE(car.take_bent(local,rest));
            float dent=0;
            for (size_t i=0;i<local.size();++i) dent=std::max(dent,glm::distance(local[i],m.p.nodes[i]));
            CHECK(dent>.001f);
            cage_car::Car next;
            next.init(m.p,glm::mat4(1));
            next.set_shape(rest,local);
            Scene wall;
            wall.wall=true;
            wall.wall_p.z=m.lo.z-1.2f;
            next.start_motion({0,0,-14},0);
            for (int i=0;i<100;++i) {
                next.step(kDt,wall);
                REQUIRE(next.finite());
                REQUIRE(glm::length(next.velocity())<20.f);
            }
            CHECK(next.velocity().z>-11.f);
            std::printf("[structure] %s %s dent %.3f peak %.2f second %.2f\n",model.dir,roof?"roof":"post",dent,peak,next.velocity().z);
        }
    }
}

// Optional full-resolution export. The file is in body.mesh vertex order.
// Keep this independent of Vulkan so QA can inspect every vehicle offline.
TEST_CASE("Deformed fleet body meshes after a severe frontal hit", "[softfleet][fleetmesh]") {
    const char* dir=std::getenv("HIT_MESH_DIR");
    std::ofstream gallery;
    if (dir) {
        std::ifstream html("tools/dev/crash_compare.html");
        REQUIRE(html.good());
        gallery.open(std::string(dir)+"/index.html");
        REQUIRE(gallery.good());
        gallery<<html.rdbuf()<<"\nconst cars=[\n";
    }
    struct Body { Kind base; const char* kit; float payload; };
    std::vector<Body> bodies;
    for (const auto& model:tuned_fleet()) bodies.push_back({model,nullptr,0});
    for (const auto& model:tuned_fleet()) {
        if (std::string_view(model.dir)=="pickup") bodies.insert(bodies.end(),{
            {model,"rescue",490},{model,"camper",330},{model,"lighttower",385}});
        if (std::string_view(model.dir)=="van") bodies.insert(bodies.end(),{
            {model,"utility",160},{model,"broadcast",280}});
    }
    REQUIRE(bodies.size()==std::size(car_structure::fleet)+5);
    for (const auto& [model,kit,payload]:bodies) {
        const std::string label=kit ? std::string(model.dir)+"_"+kit:model.dir;
        CAPTURE(label);
        std::vector<glm::vec3> body;
        auto m=build(model.dir,0,&model,&body);
        if (kit) {
            std::ifstream file(std::string("assets/fleet/")+kit+".mesh");
            REQUIRE(file.good());
            std::string line;
            const size_t baseCount=body.size();
            while (std::getline(file,line)) {
                glm::vec3 v;
                if (std::sscanf(line.c_str(),"%f %f %f",&v.x,&v.y,&v.z)!=3) continue;
                body.push_back(v);
                m.lo=glm::min(m.lo,v);
                m.hi=glm::max(m.hi,v);
            }
            REQUIRE(body.size()>baseCount);
            m.cage=car_damage::build_cage(body.data(),body.size(),m.lo,m.hi);
            m.p.nodes=m.cage.rest;
            m.p.beams.clear();
            for (const auto& beam:m.cage.beams) m.p.beams.push_back({beam.a,beam.b});
            m.p.d.mass+=payload;
            m.p.d.com_height+=payload*.00016f;
            m.p.d.front_weight-=payload*.00009f;
        }
        REQUIRE(m.real);
        REQUIRE(body.size()%3==0);
        Scene wall;
        wall.wall=true;
        wall.wall_p.z=m.lo.z-1.6f;
        cage_car::Car car;
        car.init(m.p,glm::mat4(1));
        car.start_motion({0,0,-27.78f},0);
        for (int i=0;i<80;++i) {
            car.step(kDt,wall);
            REQUIRE(car.finite());
        }
        car_damage::State state;
        state.reset(m.cage);
        std::vector<float> rest;
        REQUIRE(car.take_bent(state.cage.pos,rest));
        REQUIRE(rest.size()==state.cage.beams.size());
        for (size_t i=0;i<rest.size();++i) state.cage.beams[i].rest=rest[i];
        car_damage::shell_damage(state,m.p.d.wheel_pos,m.p.d.wheel_radius);
        float arms[4]{};
        glm::vec3 hubs[4]{};
        for (int w=0;w<4;++w) {
            arms[w]=car.arm_damage(w);
            hubs[w]=car.corner(w).bend;
            state.history[w]=car.corner(w);
        }
        car_damage::hub_damage(state,hubs,m.p.d.wheel_pos,arms);
        // Compare both local horizontal coordinates at the same instant.
        // Vertical motion travels independently with each pose.
        car_damage::State remote;
        remote.reset(state.cage);
        const auto packet=car_damage::encode(state,3);
        uint8_t id=0;
        REQUIRE(car_damage::decode(packet.data(),packet.size(),id,remote));
        const auto inverse=glm::inverse(car.pose());
        float nominal_error=0,remote_error=0;
        for (int w=0;w<4;++w) {
            const auto nominal=m.p.d.wheel_pos[w];
            auto delta=glm::vec3(inverse*car.wheel(w).xf[3])-nominal;
            delta.y=0;
            const auto shift=remote.wheel_shift(w,nominal,m.p.d.wheel_radius);
            const auto error=glm::distance(shift,delta);
            CAPTURE(w,delta.x,delta.z,shift.x,shift.z);
            // Half a centimetre of rounding per cage axis and a
            // quantised peak must stay inside 6 mm at the wheel.
            CHECK(error<.006f);
            CHECK(std::abs(arms[w]-remote.arm_peak[w])<.002f);
            nominal_error=std::max(nominal_error,glm::length(delta));
            remote_error=std::max(remote_error,error);
        }
        std::printf("[pickup] %s nominal %.4f remote %.4f\n",label.c_str(),nominal_error,remote_error);
        std::vector<car_damage::Frame> rf,nf;
        car_damage::frames(state.cage,true,rf); car_damage::frames(state.cage,false,nf);
        std::ofstream out;
        if (dir) {
            out.open(std::string(dir)+"/"+label+".xyz",std::ios::binary);
            REQUIRE(out.good());
        }
        car_damage::Sheet sheet;
        if (car_damage::max_displacement(state.cage)>.025f) sheet.solve(state.cage);
        crash_review::Surface before(m.lo,m.hi),after(m.lo,m.hi);
        float maxDent=0,stretch=0;
        size_t invalid=0,edges=0,stretched=0;
        for (size_t i=0;i<body.size();i+=dir?3:3*std::max(size_t(1),body.size()/9000)) {
            glm::vec3 q[3];
            for (int j=0;j<3;++j) {
                const auto p=body[i+j];
                const auto bind=car_damage::bind_vertex(state.cage,rf,p);
                glm::vec3 normal; float scratch;
                car_damage::deform(state,rf,nf,bind,p,{0,1,0},q[j],normal,scratch);
                sheet.apply(state,p,false,q[j],scratch);
                if (!std::isfinite(q[j].x+q[j].y+q[j].z)) ++invalid;
                maxDent=std::max(maxDent,glm::distance(q[j],p));
                if (dir) out.write(reinterpret_cast<const char*>(&q[j].x),3*sizeof(float));
            }
            for (int j=0;j<3;++j) {
                const int k=(j+1)%3;
                const float length=glm::distance(body[i+j],body[i+k]);
                if (length<.05f) continue;
                ++edges;
                const float ratio=glm::distance(q[j],q[k])/length;
                stretch=std::max(stretch,ratio);
                if (ratio>2) ++stretched;
            }
            if (dir) {
                before.add(body[i],body[i+1],body[i+2]);
                after.add(q[0],q[1],q[2]);
            }
        }
        if (dir) {
            out.close(); REQUIRE(out.good());
            gallery<<"['"<<label<<"',"<<maxDent<<","<<stretch;
            const float changed=before.write(gallery,after);
            gallery<<","<<changed<<"],\n";
            std::printf("[surface] %s changed %.2f %%\n",label.c_str(),100.f*changed);
            CHECK(changed>0);
        }
        CHECK(invalid==0);
        CHECK(maxDent>.01f);
        REQUIRE(edges>0);
        CHECK(stretched==0);
        CHECK(stretch<=2.f);
        std::printf("[mesh] %s dent %.3f max stretch %.2f over 2x %zu / %zu\n",label.c_str(),maxDent,stretch,stretched,edges);
    }
    if (dir) {
        gallery<<"];display(cars);</script></html>\n";
        gallery.close();
        REQUIRE(gallery.good());
    }
}

TEST_CASE("Every fleet body has working structural and visible damage", "[softfleet]") {
    const auto fleet=tuned_fleet();
    const Built striker = build("saloon");
    REQUIRE(striker.real);
    std::ofstream plot;
    if (const char* path = std::getenv("HIT_FLEET_OUTPUT")) plot.open(path);
    for (const auto& model : fleet) {
        CAPTURE(model.dir);
        std::vector<glm::vec3> body;
        const auto m = build(model.dir,0,&model,&body);
        REQUIRE(m.real);
        REQUIRE(m.track > 0.0f);
        REQUIRE(m.wheelbase > 0.0f);
        REQUIRE(m.p.nodes.size() >= 8);
        REQUIRE(m.p.beams.size() >= 8);
        car_damage::State state;
        state.reset(m.cage);
        const auto* hd = npc::car_handling(model.dir);
        REQUIRE(hd != nullptr);
        REQUIRE(hd->on);
        {
            for (float offset : {0.0f,0.65f}) {
                Scene scene;
                cage_car::Car a,b;
                a.init(striker.p,glm::mat4(1));
                b.init(m.p,glm::translate(glm::mat4(1),glm::vec3(offset,0,striker.lo.z-m.hi.z-0.45f)));
                for (int i=0;i<90;++i) { a.step(kDt,scene); b.step(kDt,scene); }
                a.start_motion({0,0,-16.7f},0);
                b.start_motion({0,0,0},0);
                float depth=0, impulse=0, min_up=1, peak=0, closing=0;
                for (int i=0;i<120;++i) {
                    const auto prev=a.velocity(), prev_b=b.velocity();
                    const auto s=a.step_pair(kDt,scene,b,scene);
                    if (offset>0 && s.contacts)
                        car_damage::contact_mark(state,s.skin_b,glm::transpose(b.rotation())*s.normal,s.strongest,s.slip);
                    depth=std::max(depth,s.penetration);
                    impulse+=s.impulse;
                    if (s.contacts && closing==0) closing=prev_b.z-prev.z;
                    peak=std::max(peak,(a.velocity().z-prev.z)/(9.81f*kDt));
                    min_up=std::min(min_up,std::min(a.rotation()[1].y,b.rotation()[1].y));
                    REQUIRE(a.finite()); REQUIRE(b.finite());
                }
                std::vector<glm::vec3> local;
                std::vector<float> rest;
                float dent=0;
                if (b.take_bent(local,rest)) {
                    REQUIRE(local.size()==m.p.nodes.size());
                    for (size_t i=0;i<local.size();++i) dent=std::max(dent,glm::distance(local[i],m.p.nodes[i]));
                    if (offset>0) {
                        state.cage.pos=local;
                        REQUIRE(rest.size()==state.cage.beams.size());
                        for (size_t j=0;j<rest.size();++j) state.cage.beams[j].rest=rest[j];
                        car_damage::shell_damage(state,m.p.d.wheel_pos,m.p.d.wheel_radius);
                    }
                }
                std::printf("[fleet] %s %.0f %.2f %.2f %.2f %.3f %.4f %.2f %.3f %.0f\n",model.dir,model.mass,offset,closing,-b.velocity().z,dent,depth,peak,min_up,impulse);
                CHECK(impulse>0);
                CHECK(depth<0.06f);
                if (offset>0) CHECK_FALSE(state.marks.empty());
                CHECK(a.resets()+b.resets()==0);
                CHECK(min_up>0.8f);
            }
        }
        std::vector<car_damage::Frame> rf,nf;
        car_damage::frames(state.cage,true,rf); car_damage::frames(state.cage,false,nf);
        REQUIRE_FALSE(rf.empty());
        float max_shift=0, max_scratch=0;
        const size_t stride=std::max(size_t(1),body.size()/5000);
        for (size_t i=0;i<body.size();i+=stride) {
            const auto v=body[i];
            const auto bind=car_damage::bind_vertex(state.cage,rf,v);
            glm::vec3 pos,normal; float scratch;
            car_damage::deform(state,rf,nf,bind,v,{0,1,0},pos,normal,scratch);
            REQUIRE(std::isfinite(pos.x+pos.y+pos.z));
            max_shift=std::max(max_shift,glm::distance(pos,v));
            max_scratch=std::max(max_scratch,scratch);
            if (plot.is_open()) plot << model.dir << ' ' << v.z << ' ' << v.y << ' ' << pos.z << ' ' << pos.y << ' ' << glm::distance(pos,v) << '\n';
        }
        std::printf("[skin] %s vertices %zu max_shift %.3f m scratch %.3f\n",model.dir,body.size(),max_shift,max_scratch);
        CHECK(max_scratch>0.0f);
        CHECK(max_shift>0.01f);
    }
}

TEST_CASE("the cars' mass against their measures: centre of mass, inertia, when they tip", "[car_hits][car_mass]") {
    std::printf("\n[car_hits] kind       real  mass   track wheelb roof   c.o.m. height (wanted)  front share (wanted)  inertia roll/pitch/yaw kg m2 (a box of its size)        tips at track/2h   sideways m/s2 to tip (grip 11.2)\n");
    for (const Kind& k : kKinds) {
        Run S; S.B = build(k.dir); S.car.init(S.B.p, glm::mat4(1.0f));
        const auto& d = S.B.p.d;
        const glm::vec3 c = S.car.com() - glm::vec3(S.car.pose()[3]);
        const glm::mat3 I = S.car.inertia();
        const glm::vec3 sz = S.B.hi - S.B.lo;
        const float m = d.mass;
        // (a solid box of the body's size: what a car's is near - measured cars have roll 0.3 .. 0.45, pitch and yaw 0.9 .. 1.1 of it)
        const glm::vec3 box(m / 12.0f * (sz.x * sz.x + sz.y * sz.y), m / 12.0f * (sz.x * sz.x + sz.z * sz.z), m / 12.0f * (sz.y * sz.y + sz.z * sz.z));
        const float zf = d.wheel_pos[0].z, zr = d.wheel_pos[2].z;
        const float front = (zr - c.z) / (zr - zf);
        const float ssf = S.B.track / (2.0f * c.y);
        std::printf("[car_hits] %-10s %-4s %6.0f  %.2f  %.2f   %.2f   %.2f (%.2f)             %.2f (%.2f)           %5.0f / %5.0f / %5.0f  (%5.0f / %5.0f / %5.0f)            %.2f               %.1f\n",
                    k.dir, S.B.real ? "yes" : "box", double(m), double(S.B.track), double(S.B.wheelbase), double(S.B.hi.y), double(c.y), double(d.com_height), double(front), double(d.front_weight),
                    double(I[2][2]), double(I[0][0]), double(I[1][1]), double(box.x), double(box.z), double(box.y), double(ssf), double(ssf * d.gravity));
        CHECK(std::abs(c.y - d.com_height) < 0.06f);
        CHECK(std::abs(front - d.front_weight) < 0.04f);
    }
}

static void load_car_boxes(const std::string& kind,std::vector<PhysicsWorld::StaticBox>& boxes) {
    std::ifstream input("assets/"+kind+"/"+(kind=="jeep" ? "jeep.json":"car.json"));
    std::stringstream body; body<<input.rdbuf();
    const auto text=body.str();
    size_t at=text.find("\"collision_boxes\"");
    auto read=[&](const char* key,glm::vec3& v) {
        at=text.find(key,at);
        if (at==std::string::npos) return false;
        at=text.find('[',at);
        return at!=std::string::npos && std::sscanf(text.c_str()+at,"[ %f , %f , %f",&v.x,&v.y,&v.z)==3;
    };
    boxes.clear();
    PhysicsWorld::StaticBox box;
    while (read("\"center\"",box.center) && read("\"half_extents\"",box.half_extents))
        boxes.push_back(box);
    REQUIRE_FALSE(boxes.empty());
}

TEST_CASE("Bruna descent keeps the tyres and chassis on the surveyed asphalt across patch changes","[bruna_drive][volcano]") {
    const std::string kind=GENERATE("suv","estate");
    const Kind spec{kind.c_str(),"car.json",1700.f};
    const auto model=build(kind.c_str(),1,&spec);
    REQUIRE(model.real);
    auto d=model.p.d;
    d.cage=true;
    d.cage_nodes=model.p.nodes;
    d.cage_beams=model.p.beams;
    load_car_boxes(kind,d.boxes);

    // From 96 stations below the summit, coast across the bend at 188 km/h.
    const auto& road=volcano::route();
    REQUIRE(road.size()>103);
    const auto start=road[road.size()-96],end=road[road.size()-103];
    const auto forward=glm::normalize(end-start);
    PhysicsWorld world;
    world.vehicle_create(d);
    REQUIRE(world.vehicle_is_cage());
    auto install=[&](glm::vec3 centre,bool ridge) {
        using namespace vehicle_ground;
        const auto origin=glm::round(glm::vec2(centre.x,centre.z)/16.f)*16.f-half_extent;
        std::vector<float> grid(samples*samples);
        for (int j=0;j<samples;++j) for (int i=0;i<samples;++i) {
            const auto p=origin+spacing*glm::vec2(i,j);
            float h=volcano::sample(p.x,p.y).height;
            // Deliberately give the incoming coarse grid a narrow raised seam.
            // There is no such step in the survey and no obstacle at this point.
            if (ridge && std::abs(glm::dot(glm::vec3(p.x,h,p.y)-start,forward)-39.f)<1.4f) h+=.14f;
            grid[j*samples+i]=h;
        }
        world.vehicle_set_ground(std::move(grid),samples,origin,spacing);
    };
    auto descend=[&](bool ridge,bool barrier) {
        install(start,false);
        world.vehicle_teleport(start+glm::vec3(0,.05f,0),std::atan2(-forward.x,-forward.z));
        for (int i=0;i<90;++i) world.step(kDt);
        PhysicsWorld::VehicleState s;
        REQUIRE(world.vehicle_state(s));
        world.vehicle_push(d.mass*(52.33f*forward-s.velocity));
        float peak=0.f;
        for (int i=0;i<120;++i) {
            if (i==65) install(end,ridge);
            const float vy=s.velocity.y;
            world.step(kDt);
            REQUIRE(world.vehicle_state(s));
            if (i>=65) peak=std::max(peak,std::abs(s.velocity.y-vy));
        }
        const float distance=glm::dot(glm::vec3(s.body[3])-start,forward);
        if (barrier) {
            CHECK(distance<40.f);
            CHECK(glm::dot(s.velocity,forward)<20.f);
        } else {
            CHECK(distance>46.f);
            CHECK(s.body[1].y>.96f);
            CHECK(std::all_of(s.wheel_contact,s.wheel_contact+4,[](bool contact){return contact;}));
        }
        return peak;
    };
    const float smooth=descend(false,false),seam=descend(true,false);
    CAPTURE(kind,smooth,seam);
    CHECK(smooth<.35f);
    CHECK(seam<smooth+.05f);

    // At the same spot a real solid across the road must still stop the car.
    const PhysicsWorld::OrientedBox wall{start+39.f*forward+glm::vec3(0,1,0),
        {4.f,2.f,.4f},std::atan2(-forward.x,-forward.z)};
    world.vehicle_set_obstacles(&wall,1);
    descend(false,true);
}

// A race car's floor is a hand over the road; the seams between a road's pieces are millimetres high. Whatever the step's phase at the
// seam, it goes over: before 2026-12-29 one pass in a few met the edge as a slope across its way (4 m/s and its tail lost, the tunnel).
TEST_CASE("A low race car crosses the seams of a road's pieces at speed","[road_seam][body_grip]") {
    const Kind spec{"comet27","car.json",1325.f};
    const auto model=build(spec.dir,1,&spec);
    REQUIRE(model.real);
    auto d=model.p.d;
    northbank::race_tune(d,false);
    d.cage=true;
    d.cage_nodes=model.p.nodes;
    d.cage_beams=model.p.beams;
    load_car_boxes("comet27",d.boxes);
    PhysicsWorld world;
    // pieces of 20 m, each a few millimetres higher or lower than the last
    std::vector<glm::vec3> tri;
    for (int k=0;k<14;++k) {
        const float z0=40.f-20.f*k,z1=z0-20.f,h=(k&1) ? .02f:.004f;
        for (const glm::vec3 p:{glm::vec3(-6,h,z0),{6,h,z0},{6,h,z1},{-6,h,z0},{6,h,z1},{-6,h,z1}}) tri.push_back(p);
    }
    world.static_set_triangles(1,tri.data(),tri.size());
    const PhysicsWorld::StreamPlace here{{0,0,-60},400.f,400.f};
    world.static_stream(&here,1);
    world.vehicle_create(d);
    REQUIRE(world.vehicle_is_cage());
    using namespace vehicle_ground;
    auto install=[&](float z) {
        const auto origin=glm::round(glm::vec2(0,z)/16.f)*16.f-half_extent;
        world.vehicle_set_ground(std::vector<float>(samples*samples,.0f),samples,origin,spacing);
    };
    float worst=0,turned=0;
    for (int phase=0;phase<12;++phase) {
        install(20.f);
        world.vehicle_teleport({0,.05f,30.f-.04f*phase},0.f);
        for (int i=0;i<90;++i) world.step(kDt);
        PhysicsWorld::VehicleState s;
        REQUIRE(world.vehicle_state(s));
        world.vehicle_push(d.mass*(glm::vec3(0,0,-45.f)-s.velocity));
        world.step(kDt);
        REQUIRE(world.vehicle_state(s));
        for (int i=0;i<300 && s.body[3].z>-150.f;++i) {
            if (i%20==0) install(s.body[3].z);
            const float v=-s.velocity.z;
            world.step(kDt);
            REQUIRE(world.vehicle_state(s));
            worst=std::max(worst,v+s.velocity.z);
            turned=std::max(turned,std::abs(s.body[2].x));
        }
    }
    std::printf("[road_seam] most speed lost in a step %.2f m/s, turned %.3f\n",worst,turned);
    CHECK(worst<.6f);
    CHECK(turned<.05f);
}

TEST_CASE("Only loose rocks get a yielding crown and rounded outline","[roadrock]") {
    const collision::AABB trunk{{-.35f,-.5f,-.35f},{.35f,4,.35f},1};
    const auto tree=road_rock::collider(trunk);
    CHECK(tree.profile==PhysStaticBox::Profile::Box);
    CHECK(tree.center-tree.half_extents==trunk.min);
    CHECK(tree.center+tree.half_extents==trunk.max);
    for (float height:{.08f,.18f,.32f,.55f,.80f,1.3f}) {
        const collision::AABB a{{-.65f,3.5f,-.65f},{.65f,4.5f+height,.65f},road_rock::boulder};
        const auto rock=road_rock::collider(a);
        const float h=rock.center.y+rock.half_extents.y-4.5f;
        CAPTURE(height,h);
        CHECK(rock.profile!=PhysStaticBox::Profile::Box);
        CHECK(h>0);
        CHECK(h<=height+.0001f);
        if (height<.2f) CHECK(h<.5f*height);
        if (height>=.55f) CHECK(h==Catch::Approx(height).margin(.00001f));
    }
}

TEST_CASE("Roadside stones let tyres pass but a direct boulder hit stops the nose","[roadrock]") {
    const std::string kind=GENERATE("saloon","pickup","apex8");
    const Kind racer{kind.c_str(),"car.json",825.f};
    const auto model=build(kind.c_str(),1,kind=="apex8" ? &racer:nullptr);
    REQUIRE(model.real);
    auto d=model.p.d;
    if (kind=="apex8") northbank::race_tune(d,true);
    d.cage=true;
    d.cage_nodes=model.p.nodes;
    d.cage_beams=model.p.beams;
    load_car_boxes(kind,d.boxes);
    constexpr float speed=20.f;
    struct Result { float left,z,up,crush,closing,slide; };
    const auto run=[&](float x,float foot,float high,bool square=false,int count=1,float launch=20.f) {
        PhysicsWorld world;
        const PhysicsWorld::StaticBox floor{{0,-1,0},{48,1,48}};
        world.add_static_boxes(&floor,1);
        collision::AABB a{{x-foot,-road_rock::buried,-foot},{x+foot,high,foot},road_rock::boulder};
        if (square) a.round=0;
        std::vector<PhysicsWorld::StaticBox> items;
        for (int j=0;j<count;++j) {
            auto stone=road_rock::collider(a);
            stone.center.z-=2.f*j;
            items.push_back(stone);
        }
        // Exercise both the single shape and the compound path.
        if (x>=0) items.push_back({{6,2,6},{.3f,2,.3f}});
        world.static_set_group(PhysicsWorld::kStaticVegetation,items.data(),items.size());
        const PhysicsWorld::StreamPlace here{{0,0,0},96,96};
        world.static_stream(&here,1);
        world.vehicle_create(d);
        REQUIRE(world.vehicle_is_cage());
        if (square) {
            const PhysicsWorld::OrientedBox box{items[0].center,items[0].half_extents,0};
            world.vehicle_set_obstacles(&box,1);
        }
        // Release six metres before the stone. No drive impulse during
        // contact can mask a stopped wheel or a wedged bumper.
        world.vehicle_teleport({0,0,6.f+48.f*kDt*launch},0);
        for (int i=0;i<80;++i) world.step(kDt);
        PhysicsWorld::VehicleState state;
        for (int i=0;i<48;++i) {
            REQUIRE(world.vehicle_state(state));
            world.vehicle_push(d.mass*glm::vec3(-state.velocity.x,0,-launch-state.velocity.z));
            world.step(kDt);
        }
        std::vector<PhysicsWorld::VehicleContact> contacts;
        Result r{};
        for (int i=0;i<int(std::round(20.f/(launch*kDt)));++i) {
            world.step(kDt);
            world.vehicle_take_contacts(contacts);
            REQUIRE(world.vehicle_state(state));
            r.up=std::max(r.up,state.velocity.y);
            for (const auto& c:contacts) {
                r.closing=std::max(r.closing,c.closing);
                r.slide=std::max(r.slide,c.slide);
            }
        }
        r.left=-state.velocity.z;
        r.z=state.body[3].z;
        std::vector<glm::vec3> nodes;
        std::vector<float> rest;
        if (world.vehicle_take_cage_bent(nodes,rest)) {
            REQUIRE(nodes.size()==model.p.nodes.size());
            for (size_t i=0;i<nodes.size();++i)
                r.crush=std::max(r.crush,glm::distance(nodes[i],model.p.nodes[i]));
        }
        std::printf("[roadrock] %s %.0f m/s x %.2f h %.2f count %d square %d left %.2f z %.2f up %.2f crush %.3f hit %.2f slide %.2f\n",
                    kind.c_str(),launch,x,high,count,int(square),r.left,r.z,r.up,r.crush,r.closing,r.slide);
        return r;
    };
    CAPTURE(kind);
    float bodyWidth=0;
    for (const auto& box:d.boxes) bodyWidth=std::max(bodyWidth,std::abs(box.center.x)+box.half_extents.x);
    const auto small=run(d.wheel_pos[1].x,.36f,.18f);
    CHECK(small.left>.85f*speed);
    CHECK(small.z<-8.f);
    CHECK(small.up>.025f);
    CHECK(small.up<2.f);
    CHECK(small.crush<.025f);
    const auto slow=run(d.wheel_pos[1].x,.36f,.18f,false,1,8.f);
    CHECK(slow.z<-4.f);
    CHECK(slow.left>4.f);
    const auto row=run(d.wheel_pos[1].x,.36f,.18f,false,4);
    CHECK(row.z<-7.f);
    CHECK(row.left>.72f*speed);
    CHECK(row.up<2.f);
    const auto medium=run(d.wheel_pos[1].x,.52f,.30f);
    CHECK(medium.z<-6.f);
    CHECK(medium.left>.65f*speed);
    CHECK(medium.up<2.5f);
    const auto oldCorner=run(bodyWidth+.84f,.95f,1.1f,true);
    for (float side:{-1.f,1.f}) {
        const auto skim=run(side*(bodyWidth+.84f),.95f,1.1f);
        CHECK(skim.left>oldCorner.left);
        CHECK(skim.crush<oldCorner.crush);
        CHECK(skim.left>.65f*speed);
        CHECK(skim.z<-5.f);
        CHECK(skim.slide>10.f);
    }
    const auto direct=run(0,.95f,1.1f);
    CHECK(direct.z>0.f);
    CHECK(direct.left<.4f*speed);
    CHECK(direct.crush>.05f);
    const auto oldSmall=run(d.wheel_pos[1].x,.36f,.18f,true);
    CHECK(small.left>oldSmall.left);
}

TEST_CASE("A car slides down the concrete parapet and stops against its end", "[rampwall][wallslide]") {
    const std::string kind=GENERATE("jeep","saloon","sportscar","pickup","apex8","comet27");
    const Kind racer{kind.c_str(),"car.json",kind=="apex8" ? 825.f:1325.f};
    const bool circuit=kind=="apex8" || kind=="comet27";
    const auto model=build(kind.c_str(),1,circuit ? &racer:nullptr);
    REQUIRE(model.real);
    auto d=model.p.d;
    if (circuit) northbank::race_tune(d,kind=="apex8");
    d.cage=true;
    d.cage_nodes=model.p.nodes;
    d.cage_beams=model.p.beams;
    d.boxes.push_back({.5f*(model.hi+model.lo),.5f*(model.hi-model.lo)});
    // The diagonal runs across two static cells. At their boundary
    // adjacent triangles are in different meshes.
    const glm::vec3 along(.6f,0,-.8f), normal(-.8f,0,-.6f);
    const int angle=GENERATE(0,6,90);
    const bool end=angle==0;
    CAPTURE(kind,angle);
    // At right angles a single full-height box masks the transition
    // from a narrow bumper to the arches and the passenger compartment.
    if (angle==90) {
        load_car_boxes(kind,d.boxes);
    }
    std::vector<glm::vec3> wall;
    auto quad=[&](glm::vec3 a,glm::vec3 b,glm::vec3 c,glm::vec3 e,glm::vec3 out) {
        if (glm::dot(glm::cross(b-a,e-a),out)<0) std::swap(b,e);
        wall.insert(wall.end(),{a,b,c,a,c,e});
    };
    auto section=[&](int i) {
        const auto face=float(i)*2.f*along;
        return ramp_wall::Section{face+.52f*normal,face,face-ramp_wall::kParapetW*normal,-.5f,0.f};
    };
    const int first=end ? 0:-12;
    section(first).cap(-along,quad);
    for (int i=first;i<16;++i) section(i).join(section(i+1),-normal,quad);
    PhysicsWorld world;
    const PhysicsWorld::StaticBox floor{{0,-1,0},{48,1,48}};
    world.add_static_boxes(&floor,1);
    world.static_set_triangles(PhysicsWorld::kStaticWorld,wall.data(),wall.size());
    const PhysicsWorld::StreamPlace here{{0,0,0},96,96};
    world.static_stream(&here,1);
    world.vehicle_create(d);
    REQUIRE(world.vehicle_is_cage());
    const float a=glm::radians(float(angle));
    const auto direction=along*std::cos(a)-normal*std::sin(a);
    const auto start=-10.f*along+normal*(end ? -.18f:angle==90 ? 5.f:1.75f)-12.f*direction;
    world.vehicle_teleport(start,std::atan2(-direction.x,-direction.z));
    for (int i=0;i<80;++i) world.step(kDt);
    const float speed=100.f/3.6f;
    std::vector<PhysicsWorld::VehicleContact> contacts;
    PhysicsWorld::VehicleState state;
    // Let the tyres spin up on the approach. Release the car well
    // before contact so no drive impulse can hide a snag.
    for (int i=0;i<52;++i) {
        REQUIRE(world.vehicle_state(state));
        const auto v=glm::vec3(state.velocity.x,0,state.velocity.z);
        world.vehicle_push(d.mass*(speed*direction-v));
        world.step(kDt);
    }
    float closing=0, slide=0, clearance=100.f;
    for (int i=0;i<100;++i) {
        world.step(kDt);
        world.vehicle_take_contacts(contacts);
        REQUIRE(world.vehicle_state(state));
        clearance=std::min(clearance,glm::dot(glm::vec3(state.body[3]),normal));
        for (const auto& c:contacts) if (std::abs(c.normal.y)<.5f) {
            closing=std::max(closing,c.closing);
            slide=std::max(slide,c.slide);
        }
    }
    const float remaining=glm::dot(state.velocity,along);
    const auto p=glm::vec3(state.body[3]);
    std::vector<glm::vec3> nodes;
    std::vector<float> rest;
    float crush=0;
    if (world.vehicle_take_cage_bent(nodes,rest)) {
        REQUIRE(nodes.size()==model.p.nodes.size());
        for (size_t i=0;i<nodes.size();++i)
            crush=std::max(crush,glm::distance(nodes[i],model.p.nodes[i]));
    }
    std::printf("[wallslide] %s end %d closing %.2f slide %.2f left %.2f along %.2f offset %.2f crush %.3f\n",
                kind.c_str(),int(end),closing,slide,remaining,glm::dot(p,along),glm::dot(p,normal),crush);
    if (angle==90) {
        std::printf("[parapet] %s nose %.2f minimum %.3f m normal speed %.2f m/s\n",
                    kind.c_str(),-model.lo.z,clearance,glm::dot(state.velocity,normal));
        CHECK(clearance>-.45f*model.lo.z);
        CHECK(std::abs(glm::dot(state.velocity,normal))<.25f*speed);
        CHECK(crush>.08f);
    } else if (end) {
        CHECK(crush>.08f);
        CHECK(remaining<.4f*speed);
        CHECK(glm::dot(p,along)<1.f);
    } else {
        CHECK(slide>.75f*speed);
        CHECK(closing<6.f);
        CHECK(crush<.06f);
        CHECK(remaining>.75f*speed);
        CHECK(glm::dot(p,along)>7.f);
        CHECK(glm::dot(p,normal)>.6f);
    }
}

TEST_CASE("a wall at 60 km/h: head-on, glancing, side-on", "[car_hits][car_wall]") {
    std::printf("\n[car_hits] wall at 60 km/h      bounce (of the speed in)  energy left after 0.4 s  spin rad/s  tilt deg  dent m  at rest after s   (glancing: speed along the wall kept)  shorter by m  peak g\n");
    for (const char* dir : { "saloon", "jeep", "van" })
        for (int way = 0; way < 3; ++way) {
            const WallHit r = wall_hit(dir, way, 60.0f);
            std::printf("[car_hits] %-7s %-9s    %.2f                      %.2f                     %.2f        %5.1f     %.2f    %.1f            %.2f      %.2f   %.0f\n", dir, way == 0 ? "head-on" : way == 1 ? "glancing" : "side-on",
                        double(r.e), double(r.energy_left), double(r.spin), double(r.tilt), double(r.dent), double(r.rest_s), double(r.along), double(r.crush), double(r.peak_g));
            CHECK(r.finite);
            if (std::getenv("VIBE_CAR_CRUSH") || std::getenv("VIBE_CAR_SHOVE") || std::getenv("HIT_K") || std::getenv("HIT_CG")) continue;      // (a comparison run: the numbers only)
            CHECK(r.e < 0.30f);                                   // (a car leaves a wall with a small part of its speed)
            if (way == 0) { CHECK(r.crush > 0.15f); CHECK(r.crush < 0.80f); }      // (its nose gives way - and not all of it)
            if (way == 1) CHECK(r.along > 0.70f);                 // (it slides along a wall it grazes)
        }
}

TEST_CASE("sideways into a kerb and up a bank; a roll once begun", "[car_hits][car_roll]") {
    std::printf("\n[car_hits] sideways into ...          tilt deg  turns  jump m  slid m  at rest s  ends up (1 on its wheels, -1 on its roof)\n");
    for (const char* dir : { "saloon", "jeep", "van" }) {
        for (float kmh : { 40.0f, 60.0f, 80.0f })
            for (int tm = 0; tm < 2; ++tm) {
                const Trip r = trip(dir, kmh, 0.15f, 0.0f, tm);
                std::printf("[car_hits] %-7s kerb 15 cm %2.0f km/h %-6s  %5.1f    %.2f   %.2f    %5.1f   %5.1f      %+.2f\n", dir, double(kmh), tm ? "brush" : "", double(r.tilt), double(r.turns), double(r.jump), double(r.slid), double(r.rest_s), double(r.up_end));
                CHECK(r.finite);
                if (std::getenv("VIBE_CAR_TRIP")) continue;
                if (kmh < 45.0f && std::string(dir) == "saloon") CHECK(r.up_end > 0.9f);      // (at 40 - 33 km/h at the kerb - a saloon is thrown about and stays on its wheels; the jeep and the van, high, go on their sides: [car_tip])
                if (kmh > 75.0f) CHECK(r.tilt > 90.0f);           // (at 80 a kerb turns it over)
            }
        for (int tm = 0; tm < 2; ++tm) {
            const Trip r = trip(dir, 60.0f, 0.35f, 1.2f, tm);
            std::printf("[car_hits] %-7s bank 35 cm 60 km/h %-6s  %5.1f    %.2f   %.2f    %5.1f   %5.1f      %+.2f\n", dir, tm ? "brush" : "", double(r.tilt), double(r.turns), double(r.jump), double(r.slid), double(r.rest_s), double(r.up_end));
            CHECK(r.finite);
        }
        {
            const Trip r = trip(dir, 60.0f, 0.0f, 0.0f, 0, 5.0f);
            std::printf("[car_hits] %-7s a roll begun (5 rad/s) at 60  %5.1f    %.2f   %.2f    %5.1f   %5.1f      %+.2f\n", dir, double(r.tilt), double(r.turns), double(r.jump), double(r.slid), double(r.rest_s), double(r.up_end));
            CHECK(r.finite);
        }
    }
}

TEST_CASE("struck in the side by an equal car and by one twice as heavy", "[car_hits][car_tbone]") {
    // (the yaw inertia: the plate car_crash takes when it is given none, and the saloon's cage as it is)
    float cage_yaw = 0.0f;
    { Run S; S.B = build("saloon"); S.car.init(S.B.p, glm::mat4(1.0f)); cage_yaw = S.car.inertia()[1][1]; }
    std::printf("\n[car_hits] T-bone at 60 km/h (car_crash::solve)     struck: speed m/s  spin rad/s  as a wall at km/h | striker: speed left m/s  as a wall at km/h | bounce | energy into metal   (yaw inertia kg m2)\n");
    for (int inert = 0; inert < 2; ++inert)
    for (float heavy : { 1.0f, 2.0f })
        for (float where : { 0.0f, 0.75f }) {          // the door; behind the rear axle
            car_crash::Body a, b;                       // a strikes b
            a.mass = 1750.0f * heavy; a.pos = glm::vec2(-(0.9f + 2.3f), where * 2.3f); a.fwd = glm::vec2(1.0f, 0.0f); a.vel = a.fwd * (60.0f / 3.6f);
            b.mass = 1750.0f; b.pos = glm::vec2(0.0f); b.fwd = glm::vec2(0.0f, -1.0f);
            if (inert == 1) { a.inertia = cage_yaw * heavy; b.inertia = cage_yaw; }
            const car_crash::Result r = car_crash::solve(a, b, glm::vec2(-0.9f, where * 2.3f), glm::vec2(1.0f, 0.0f));
            const float e_before = car_crash::kinetic(a);
            // (the bounce: how fast the two POINTS OF CONTACT part along the normal, of how fast they closed - the
            //  middles' speeds said -0.34 and -0.42 off the middle, where the struck car turns away from the blow)
            const glm::vec2 hp(-0.9f, where * 2.3f);
            car_crash::Body a2 = a, b2 = b;
            a2.vel += r.dv_a; a2.w += r.dw_a; b2.vel += r.dv_b; b2.w += r.dw_b;
            const float out = glm::dot(car_crash::point_vel(b2, hp) - car_crash::point_vel(a2, hp), glm::vec2(1.0f, 0.0f)) / std::max(r.closing, 0.1f) * (60.0f / 3.6f);
            std::printf("[car_hits] striker x%.0f, %-20s          %5.1f              %+.2f       %4.0f              | %5.1f                    %4.0f              | %.2f   | %.0f %%            (%s %.0f)\n", double(heavy), where == 0.0f ? "the door" : "behind the rear axle",
                        double(glm::length(r.dv_b)), double(r.dw_b), double(r.ebs_b * 3.6f), double(glm::length(a.vel + r.dv_a)), double(r.ebs_a * 3.6f), double(out / (60.0f / 3.6f)), double(100.0f * r.energy / e_before),
                        inert ? "cage" : "plate", double(inert ? cage_yaw : car_crash::plate_inertia(1750.0f, 0.9f, 2.3f)));
            CHECK(out / (60.0f / 3.6f) > -0.01f);                // (the points of contact part, or stay together: never still closing)
            CHECK(out / (60.0f / 3.6f) < 0.15f);
            CHECK(r.hit);
            // momentum is kept; the heavier striker loses less speed; the struck car takes the larger share when it is the lighter
            CHECK(std::abs(a.mass * r.dv_a.x + b.mass * r.dv_b.x) < 1.0f);
        }
}

// ---- what hard driving does to the shell: a drop on its wheels, and a kerb met head-on at speed
TEST_CASE("hard driving does not dent the car: a drop on its wheels, a kerb at speed", "[car_hits][car_drive]") {
    std::printf("\n[car_hits] hard driving        dent m after a drop of 0.5 m / 1.0 m / 2.0 m on its wheels;  a 12 cm kerb head-on at 50 / 90 km/h\n");
    for (const Kind& k : kKinds) {
        float dent[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
        bool finite = true;
        for (int i = 0; i < 3; ++i) {
            const float drop = i == 0 ? 0.5f : i == 1 ? 1.0f : 2.0f;
            Run S; S.init(k.dir, 0, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, drop, 0.0f)));
            for (int s = 0; s < 240; ++s) { S.step(); finite = finite && S.car.finite(); }
            dent[i] = S.dent();
        }
        for (int i = 0; i < 2; ++i) {
            Run S; S.init(k.dir, 0, glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0.0f, 1.0f, 0.0f)));      // (facing +x)
            S.throw_at(glm::vec3((i == 0 ? 50.0f : 90.0f) / 3.6f, 0.0f, 0.0f));
            S.world.step_x = S.car.com().x + 6.0f; S.world.step_h = 0.12f; S.world.step_w = 0.0f;
            for (int s = 0; s < 360; ++s) { S.step(); finite = finite && S.car.finite(); }
            dent[3 + i] = S.dent();
        }
        std::printf("[car_hits] %-10s          %.3f / %.3f / %.3f                                         %.3f / %.3f\n", k.dir, double(dent[0]), double(dent[1]), double(dent[2]), double(dent[3]), double(dent[4]));
        CHECK(finite);
        for (float x : dent) CHECK(x < 0.02f);
    }
}

// ---------------------------------------------------------------------------------------------------
// ROUND 3 (2026-12-04): where the kerb begins to turn a car over; a T-bone between two cages; what a dent does to
// the driving; what a hit costs the pieces.
namespace {
// a vec3 of a json array ("key": [a, b, c])
glm::vec3 json_vec3(const std::string& s, const char* key, glm::vec3 dflt) {
    const size_t i = s.find(std::string("\"") + key + "\"");
    if (i == std::string::npos) return dflt;
    const size_t b = s.find('[', i);
    if (b == std::string::npos) return dflt;
    glm::vec3 v;
    return std::sscanf(s.c_str() + b + 1, " %f , %f , %f", &v.x, &v.y, &v.z) == 3 ? v : dflt;
}
std::string read_file(const std::string& p) { std::ifstream f(p); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
std::vector<glm::vec3> mesh_points(const char* dir) {
    std::vector<glm::vec3> pts;
    std::ifstream m(std::string("assets/") + dir + "/body.mesh");
    std::string line;
    while (std::getline(m, line)) {
        if (line.empty() || line[0] == 'm') continue;
        glm::vec3 v; if (std::sscanf(line.c_str(), "%f %f %f", &v.x, &v.y, &v.z) == 3) pts.push_back(v);
    }
    return pts;
}
// The car's pieces cut by the game's own rule (piece_of), each piece's box from its own points; the wheels.
struct Damage { car_damage::State st; car_damage::Pieces pc; car_damage::Shape sh; };
Damage damage_of(const Built& B, const char* dir) {
    Damage D;
    const std::vector<glm::vec3> pts = mesh_points(dir);
    const std::string js = read_file(std::string("assets/") + dir + "/car.json");
    car_damage::Shape& s = D.sh;
    s.lo = B.lo; s.hi = B.hi; s.hull_x = 0.5f * json_num(js, "hull_width", 2.0f * std::min(std::abs(B.lo.x), B.hi.x) - 0.04f);
    for (int w = 0; w < 4; ++w) s.wheel[w] = B.p.d.wheel_pos[w];
    s.wheel_r = B.p.d.wheel_radius;
    s.seat = json_vec3(js, "seat_driver", s.seat);
    s.steering_hub = json_vec3(js, "steering_hub", s.steering_hub);
    s.bonnet_rear_z = json_num(js,"bonnet_rear_z",0.f);
    s.bonnet_y = car_damage::bonnet_top(s, pts.data(), pts.size());
    s.boot = std::string(dir) == "saloon" || std::string(dir) == "sportscar" || std::string(dir) == "muscle" ? 1 : 2;
    s.boot_y = json_num(js,"deck_lid_y",car_damage::boot_top(s, pts.data(), pts.size()));
    if (json_num(js,"deck_lid_y",0.f)>0.f) s.boot=1;
    glm::vec3 lo[car_damage::kPieces], hi[car_damage::kPieces];
    for (int k = 0; k < car_damage::kPieces; ++k) { lo[k] = glm::vec3(1e9f); hi[k] = glm::vec3(-1e9f); }
    for (const glm::vec3& q : pts) { const int k = car_damage::piece_of(s, q); lo[k] = glm::min(lo[k], q); hi[k] = glm::max(hi[k], q); }
    for (int k = 1; k < car_damage::kPieces; ++k)
        if (lo[k].x <= hi[k].x) { D.pc.has[k] = true; D.pc.c[k] = 0.5f * (lo[k] + hi[k]); D.pc.h[k] = glm::max(0.5f * (hi[k] - lo[k]), glm::vec3(0.02f)); }
    for (int w = 0; w < 4; ++w) D.pc.wheel[w] = s.wheel[w];
    D.pc.wheel_r = s.wheel_r;
    D.st.reset(car_damage::build_cage(pts.data(), pts.size(), B.lo, B.hi));
    return D;
}
TEST_CASE("Road car bonnets detach below the windscreen and the rear decks clear the wing and hoops", "[roadcars][vehicles]") {
    for (const auto& model:tuned_fleet()) {
        const std::string_view name=model.dir;
        if (npc::road_model(name)<0) continue;
        CAPTURE(name);
        const auto d=damage_of(build(model.dir,0,&model),model.dir);
        REQUIRE(d.sh.bonnet_rear_z<0.f);
        REQUIRE(d.pc.has[car_damage::kBonnet]);
        CHECK(d.pc.c[car_damage::kBonnet].z+d.pc.h[car_damage::kBonnet].z<=d.sh.bonnet_rear_z+.001f);
        CHECK(d.pc.has[car_damage::kGrille]);
        CHECK(d.pc.has[car_damage::kBoot]);
        CHECK(d.sh.boot==((name=="strada" || name=="luma") ? 1:2));
    }
}

// The engine's health and power from the cage's crush (the same rule as vk_engine car_damage.cpp
// car_engine_health / car_engine_power: the front third's worst crush, a little for the worst anywhere).
float engine_power_of(const std::vector<glm::vec3>& built, const std::vector<glm::vec3>& now, float* health = nullptr) {
    float z0 = 1e9f, z1 = -1e9f;
    for (const glm::vec3& p : built) { z0 = std::min(z0, p.z); z1 = std::max(z1, p.z); }
    const float zf = z0 + 0.33f * (z1 - z0);
    float bay = 0.0f, any = 0.0f;
    for (size_t i = 0; i < built.size() && i < now.size(); ++i) {
        const float d = glm::distance(built[i], now[i]);
        any = std::max(any, d);
        if (built[i].z < zf) bay = std::max(bay, d);
    }
    const float h = std::clamp(1.0f - 0.92f * glm::smoothstep(0.03f, 0.42f, bay) - 0.3f * glm::smoothstep(0.35f, 0.9f, any), 0.0f, 1.0f);
    if (health) *health = h;
    return h < 0.08f ? 0.0f : glm::mix(0.33f, 1.0f, glm::smoothstep(0.08f, 0.85f, h));
}
// The car's shape now in its own frame (as built: B.p.nodes), from the rigid frame.
std::vector<glm::vec3> local_shape(const cage_car::Car& c) {
    const glm::mat4 P = c.pose();
    const glm::mat3 Rt = glm::transpose(glm::mat3(P));
    std::vector<glm::vec3> o = c.nodes_world();
    for (glm::vec3& x : o) x = Rt * (x - glm::vec3(P[3]));
    return o;
}
// A car's outline on the ground plan from its shell's points (car_crash's box) and its body for car_crash::solve
// (its real yaw inertia: the cage's own).
car_crash::Box plan_box(const cage_car::Car& c) {
    const glm::mat3 R = c.rotation();
    const glm::vec2 ax = glm::normalize(glm::vec2(R[0].x, R[0].z)), az = glm::normalize(glm::vec2(R[2].x, R[2].z));
    const glm::vec2 o(c.com().x, c.com().z);
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    for (const glm::vec3& p : c.nodes_world()) {
        const glm::vec2 r = glm::vec2(p.x, p.z) - o;
        x0 = std::min(x0, glm::dot(r, ax)); x1 = std::max(x1, glm::dot(r, ax));
        z0 = std::min(z0, glm::dot(r, az)); z1 = std::max(z1, glm::dot(r, az));
    }
    car_crash::Box b;
    b.ax = ax; b.az = az; b.hx = 0.5f * (x1 - x0); b.hz = 0.5f * (z1 - z0);
    b.c = o + ax * (0.5f * (x0 + x1)) + az * (0.5f * (z0 + z1));
    return b;
}
car_crash::Body plan_body(const cage_car::Car& c, float mass, const car_crash::Box& b) {
    car_crash::Body k;
    k.mass = mass; k.inertia = c.inertia()[1][1];
    k.pos = glm::vec2(c.com().x, c.com().z); k.vel = glm::vec2(c.velocity().x, c.velocity().z);
    k.fwd = -b.az; k.w = c.angular_velocity().y; k.half_w = b.hx; k.half_l = b.hz;
    return k;
}
float length_along(const cage_car::Car& c, glm::vec3 d) {
    float lo = 1e9f, hi = -1e9f;
    for (const glm::vec3& x : c.nodes_world()) { const float s = glm::dot(x, d); lo = std::min(lo, s); hi = std::max(hi, s); }
    return hi - lo;
}

// TWO CAGES: a saloon (heavy x its mass) drives at 60 km/h into the left side of a standing saloon, its middle
// `at_z` along the struck car (0: the doors; 1.8: behind the rear axle). Each step the two outlines are tested; where
// they touch, the blow that stops the two points of contact closing (car_crash::solve with the cages' own masses and
// yaw inertias, no bounce, car_crash's friction) is given to BOTH cages where they meet (local_impulse, as the game
// gives it to the driven car) - so the noses crush, the struck car is shoved and turned on its own tyres.
struct TBone { float closing = 0.0f, b_speed = 0.0f, b_spin = 0.0f, b_slide = 0.0f, b_turn = 0.0f, a_left = 0.0f, a_crush = 0.0f, b_crush = 0.0f, bounce = 0.0f, b_tilt = 0.0f;
               float pred_dv = 0.0f, pred_dw = 0.0f; bool finite = true; };
TBone tbone_cage(float heavy, float at_z) {
    TBone r;
    Run B; B.init("saloon");
    Run A;
    A.B = build("saloon");
    A.B.p.d.mass *= heavy;
    A.car.init(A.B.p, glm::translate(glm::mat4(1.0f), glm::vec3(-6.0f, 0.0f, at_z)) * glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0.0f, 1.0f, 0.0f)));      // (facing +x)
    A.settle(1.0f);
    {   // (its nose 0.3 m from the struck car's side)
        glm::vec2 n;
        const float g = car_crash::gap(plan_box(A.car), plan_box(B.car), n);
        A.car.shift(glm::vec3(g - 0.3f, 0.0f, 0.0f));
    }
    const float v = 60.0f / 3.6f;
    A.throw_at(glm::vec3(v, 0.0f, 0.0f));
    const glm::vec3 b0 = B.car.com();
    const float yaw0 = std::atan2(B.fwd().x, -B.fwd().z);
    float t_hit = -1.0f;
    glm::vec2 n_hit(1.0f, 0.0f);
    for (int i = 0; i < 120 * 6; ++i) {
        const car_crash::Box ba = plan_box(A.car), bb = plan_box(B.car);
        glm::vec2 n;
        const float g = car_crash::gap(ba, bb, n);
        if (g < 0.03f) {
            const glm::vec2 p = car_crash::contact(ba, bb);
            const car_crash::Body ka = plan_body(A.car, A.M(), ba), kb = plan_body(B.car, B.M(), bb);
            const car_crash::Result R = car_crash::solve(ka, kb, p, n, 0.0f);
            if (R.hit) {
                if (t_hit < 0.0f) {
                    t_hit = A.t; r.closing = R.closing; n_hit = n;
                    const car_crash::Result P = car_crash::solve(ka, kb, p, n);      // (what car_crash says of the whole blow, at once)
                    r.pred_dv = glm::length(P.dv_b); r.pred_dw = P.dw_b;
                }
                const glm::vec3 J(n.x * R.jn + R.tangent.x * R.jt, 0.0f, n.y * R.jn + R.tangent.y * R.jt);
                const glm::vec3 p3(p.x, 0.55f, p.y);
                B.car.local_impulse(J, p3, 1.4f);
                A.car.local_impulse(-J, p3, 1.4f);
            }
        }
        A.step(); B.step();
        r.finite = r.finite && A.car.finite() && B.car.finite();
        if (t_hit >= 0.0f) {
            const float since = A.t - t_hit;
            r.b_spin = std::max(r.b_spin, std::abs(B.car.angular_velocity().y));
            r.b_tilt = std::max(r.b_tilt, B.tilt_deg());
            if (since < 0.3f) r.b_speed = std::max(r.b_speed, glm::length(glm::vec2(B.car.velocity().x, B.car.velocity().z)));
            if (std::abs(since - 0.25f) < 0.5f * kDt) {
                r.a_left = glm::length(A.car.velocity());
                // (the bounce: the points of contact parting along the blow's normal, of the speed they closed at)
                const car_crash::Box ba2 = plan_box(A.car), bb2 = plan_box(B.car);
                const glm::vec2 p = car_crash::contact(ba2, bb2);
                const glm::vec2 rel = car_crash::point_vel(plan_body(B.car, B.M(), bb2), p) - car_crash::point_vel(plan_body(A.car, A.M(), ba2), p);
                r.bounce = glm::dot(rel, n_hit) / std::max(r.closing, 0.1f);
            }
            if (since > 0.5f && B.at_rest() && A.at_rest()) break;
        }
    }
    r.b_slide = glm::distance(glm::vec2(B.car.com().x, B.car.com().z), glm::vec2(b0.x, b0.z));
    r.b_turn = glm::degrees(std::abs(std::remainder(std::atan2(B.fwd().x, -B.fwd().z) - yaw0, 6.2831853f)));
    {   // (how far in each was pushed where it was struck: the striker's nose - its front half, toward +z in its frame -, the
        //  struck car's left side - toward +x)
        const std::vector<glm::vec3> a = local_shape(A.car), b = local_shape(B.car);
        for (size_t i = 0; i < a.size(); ++i) if (A.B.p.nodes[i].z < 0.0f) r.a_crush = std::max(r.a_crush, a[i].z - A.B.p.nodes[i].z);
        for (size_t i = 0; i < b.size(); ++i) if (B.B.p.nodes[i].x < 0.0f) r.b_crush = std::max(r.b_crush, b[i].x - B.B.p.nodes[i].x);
    }
    return r;
}
}  // namespace

TEST_CASE("sideways into a 15 cm kerb: the least speed that turns a car over", "[car_hits][car_tip]") {
    // (thrown sideways 0.3 m short of the kerb, so it meets it at nearly the speed it was thrown at; the speed is the one
    //  its wheels met the kerb with - km/h, in 1 km/h steps of the throw; the tyre before)
    std::printf("\n[car_hits] sideways into a 15 cm kerb (km/h when it meets it)   tilted past 45 deg from   on its side (past 90) from   on its roof from\n");
    for (const char* dir : { "saloon", "jeep", "van" }) {
        float t45 = -1.0f, t90 = -1.0f, roof = -1.0f;
        for (float kmh = 16.0f; kmh <= 80.0f; kmh += 1.0f) {
            const Trip r = trip(dir, kmh, 0.15f, 0.0f, 0, 0.0f, 0.3f);
            CHECK(r.finite);
            const float at = r.v_kerb * 3.6f;
            if (t45 < 0.0f && r.tilt > 45.0f) t45 = at;
            if (t90 < 0.0f && r.tilt > 90.0f) t90 = at;
            if (roof < 0.0f && r.up_end < -0.5f) roof = at;
            if (t90 > 0.0f && roof > 0.0f) break;
        }
        std::printf("[car_hits] %-7s                                          %4.1f                       %4.1f                          %4.1f\n", dir, double(t45), double(t90), double(roof));
        if (std::getenv("VIBE_CAR_TRIP") || std::getenv("VIBE_CAR_CORE") || std::getenv("VIBE_CAR_PIVOT")) continue;      // (a comparison run: the numbers only)
        if (std::string(dir) == "saloon") { CHECK(t90 >= 25.0f); CHECK(t90 <= 36.0f); }
    }
}

TEST_CASE("a T-bone between two cages: the struck car shoved and turned, the striker's nose crushed", "[car_hits][car_tbone_cage]") {
    std::printf("\n[car_hits] T-bone at 60 km/h, cage on cage   closing m/s | struck: speed m/s  spin rad/s  turned deg  slid m  tilt deg | striker: speed left m/s  nose pushed in m | struck side pushed in m | bounce | car_crash::solve at once: speed / spin\n");
    for (float heavy : { 1.0f, 2.0f })
        for (float at_z : { 0.0f, 1.8f }) {
            const TBone r = tbone_cage(heavy, at_z);
            std::printf("[car_hits] striker x%.0f, %-20s     %5.1f   |      %5.1f        %+5.2f      %5.1f      %4.1f    %4.1f   |      %5.1f                  %.2f        |        %.2f           | %+.2f  |   %.1f / %+.2f\n",
                        double(heavy), at_z == 0.0f ? "the door" : "behind the rear axle", double(r.closing), double(r.b_speed), double(r.b_spin), double(r.b_turn), double(r.b_slide), double(r.b_tilt),
                        double(r.a_left), double(r.a_crush), double(r.b_crush), double(r.bounce), double(r.pred_dv), double(r.pred_dw));
            CHECK(r.finite);
            CHECK(r.closing > 14.0f);
            CHECK(r.bounce > -0.05f);                                 // (they do not go on closing)
            CHECK(r.bounce < 0.35f);                                  // (metal does not bounce)
            if (heavy < 1.5f && at_z == 0.0f) { CHECK(r.a_crush > 0.05f); CHECK(r.b_crush > 0.05f); }      // (square into the doors: both give)
            if (at_z > 1.0f) CHECK(r.b_spin > 1.0f);                  // (struck behind its rear axle: it is turned round)
        }
}

TEST_CASE("a damaged car drives worse: a bent front wheel pulls, a crushed nose loses power", "[car_hits][car_harm]") {
    // (a) the front left corner struck at 40 km/h (the damage's own blow, as the game deals it to the driven car); then
    //     driven straight at 60 km/h with the wheel centred for 100 m: the steering bias and the grip the game gives it
    const Built B = build("saloon");
    std::printf("\n[car_hits] driving after a hit (saloon)            toe FL/FR deg   camber FL/FR deg   steer bias (of the lock)   grip FL/FR   | 100 m straight at 60 km/h, wheel centred: off the line m  heading deg\n");
    for (float kmh : { 0.0f, 25.0f, 40.0f, 60.0f }) {
        Damage D = damage_of(B, "saloon");
        if (kmh > 0.0f) {
            const glm::vec3 p(B.lo.x + 0.05f, 0.5f, B.p.d.wheel_pos[0].z - 0.35f);
            car_damage::hit(D.st, D.pc, p, glm::normalize(glm::vec3(1.0f, 0.0f, 0.6f)), kmh / 3.6f, 0.0f, 1.0f, false);
        }
        // (as car_steer_bias: the cage's bend at the front wheels and their own alignment)
        const float cage_toe = 0.5f * (car_damage::toe(D.st.cage, B.p.d.wheel_pos[0]) + car_damage::toe(D.st.cage, B.p.d.wheel_pos[1]));
        const float bias = car_deform::steer_pull(D.st.align[0], D.st.align[1], B.p.d.max_steer, cage_toe);
        float grip[4], drag[4] = { 0, 0, 0, 0 };
        for (int w = 0; w < 4; ++w) grip[w] = car_deform::grip_left(D.st.align[w]);
        Run S; S.init("saloon");
        S.car.set_surface(grip, drag);
        S.car.input(1.0f, bias, 0.0f, 0.0f, 1.0f);
        // (up to speed with the bias held - the driver lets it run; then 100 m held at 60 km/h)
        const float v = 60.0f / 3.6f;
        for (int i = 0; i < 2400 && glm::length(S.car.velocity()) < v; ++i) S.step();
        const glm::vec3 p0 = S.car.com(), f0 = glm::normalize(glm::vec3(S.fwd().x, 0.0f, S.fwd().z));
        const float h0 = std::atan2(f0.x, -f0.z);
        for (int i = 0; i < 2400 && glm::dot(S.car.com() - p0, f0) < 100.0f; ++i) {
            S.car.input(std::clamp(0.25f + (v - glm::length(S.car.velocity())) * 0.5f, 0.0f, 1.0f), bias, 0.0f, 0.0f, -1.0f);
            S.step();
        }
        const glm::vec3 d = S.car.com() - p0;
        const float off = glm::length(d - f0 * glm::dot(d, f0));
        const float turned = glm::degrees(std::remainder(std::atan2(S.fwd().x, -S.fwd().z) - h0, 6.2831853f));
        std::printf("[car_hits]   front left corner at %2.0f km/h          %+4.1f / %+4.1f     %+4.1f / %+4.1f         %+.3f                 %.2f / %.2f  |   %6.1f                       %+6.1f\n", double(kmh),
                    double(glm::degrees(D.st.align[0].toe)), double(glm::degrees(D.st.align[1].toe)), double(glm::degrees(D.st.align[0].camber)), double(glm::degrees(D.st.align[1].camber)),
                    double(bias), double(grip[0]), double(grip[1]), double(off), double(turned));
        CHECK(S.car.finite());
        if (kmh == 0.0f) CHECK(off < 1.0f);
        if (kmh == 25.0f) CHECK(off < 1.0f);                     // (a light knock: under a metre in 100 m with the wheel let go)
        if (kmh == 60.0f) { CHECK(off > 1.5f); CHECK(off < 6.0f); }      // (a hard one: about a lane's width - before 2026-12-04 round 4, 121 m)
    }
    // (b) head-on into a wall at 30 / 45 / 60 km/h: the engine's power the game leaves it (car_engine_power, from the cage's
    //     crush) and 0-100 with that throttle
    std::printf("[car_hits] power after a head-on (saloon)        nose crushed m   engine health   power   | 0-100 km/h s\n");
    for (float kmh : { 0.0f, 30.0f, 45.0f, 60.0f }) {
        float health = 1.0f, epow = 1.0f, crush = 0.0f;
        if (kmh > 0.0f) {
            std::vector<glm::vec3> shape;
            const WallHit w = wall_hit("saloon", 0, kmh, 0, &shape);
            crush = w.crush;
            epow = engine_power_of(B.p.nodes, shape, &health);
        }
        Run S; S.init("saloon");
        float t100 = -1.0f;
        for (int i = 0; i < 120 * 40; ++i) {
            S.car.input(epow, 0.0f, 0.0f, 0.0f, epow);
            S.step();
            if (glm::length(S.car.velocity()) * 3.6f >= 100.0f) { t100 = S.t; break; }
        }
        std::printf("[car_hits]   head-on at %2.0f km/h                    %.2f           %3.0f %%        %3.0f %%  |  %5.2f\n", double(kmh), double(crush), double(100.0f * health), double(100.0f * epow), double(t100));
    }
}

TEST_CASE("what a hit costs the pieces: hit points per metre of the cage's yield", "[car_hits][car_hp]") {
    // The game: the blow's own hit (car_damage::hit at the closing speed, where it landed) and then the cage's overload,
    // `hp_per_m` x each beam's metres of yield to the pieces mounted within kMountReach of it (car_damage::overload by
    // beam; vk_engine car_damage.cpp passes kHpPerMetre). A head-on, a glancing blow, a side-on blow into a wall.
    std::printf("\n[car_hits] a wall at 60 and 30 km/h: the pieces' hit points left (%%), by hit points per metre of yield;  * = came off\n");
    std::printf("[car_hits] car     blow   km/h yield m | per m  bumperF bumperR bonnet  boot  wingL wingR doorL doorR   off  (the blow's own hit alone: off)\n");
    for (float kmh : { 60.0f, 30.0f })
    for (const char* dir : { "saloon", "jeep", "van" })
        for (int way = 0; way < 3; ++way) {
            std::vector<float> ov, ob; std::vector<glm::vec3> pts;
            const Built B = build(dir);
            const WallHit w = wall_hit(dir, way, kmh, 0, nullptr, &ov, &pts, -1.0f, &ob);
            float total = 0.0f;
            for (float o : ov) total += o;
            total *= 0.5f;      // (each beam's yield is counted at both its ends)
            if (std::getenv("C3_OV") && std::string(dir) == "saloon") for (size_t i = 0; i < ov.size(); ++i) if (ov[i] > 0.05f) { std::printf("OV %d %zu  %+.2f %+.2f %+.2f  %.2f", way, i, double(pts[i].x), double(pts[i].y), double(pts[i].z), double(ov[i])); std::putchar(10); }
            // where the blow landed and which way, in the car's frame (the front is -z, the right +x)
            const glm::vec3 p = way == 0 ? glm::vec3(0.0f, 0.5f, B.lo.z) : way == 1 ? glm::vec3(B.lo.x * 0.6f, 0.5f, B.lo.z + 0.2f) : glm::vec3(B.hi.x, 0.6f, 0.0f);
            const glm::vec3 n_in = way == 0 ? glm::vec3(0.0f, 0.0f, 1.0f) : way == 1 ? glm::normalize(glm::vec3(0.5f, 0.0f, 0.87f)) : glm::vec3(-1.0f, 0.0f, 0.0f);
            const float closing = way == 1 ? kmh / 3.6f * 0.5f : kmh / 3.6f;
            int off_hit = 0;
            { Damage D = damage_of(B, dir); car_damage::hit(D.st, D.pc, p, n_in, closing, way == 1 ? 14.0f : 0.0f, 1.0f, false); for (int k = 1; k < car_damage::kPieces; ++k) off_hit += (D.st.lost >> k) & 1; }
            for (float per_m : { 600.0f, car_damage::kHpPerMetre, 150.0f }) {
                Damage D = damage_of(B, dir);
                car_damage::hit(D.st, D.pc, p, n_in, closing, way == 1 ? 14.0f : 0.0f, 1.0f, false);
                car_damage::overload(D.st, D.pc, pts, ov, per_m, &ob);      // (by beam, as the game)
                int off = 0;
                std::printf("[car_hits] %-7s %-9s %2.0f %5.2f  |  %4.0f ", dir, way == 0 ? "head-on" : way == 1 ? "glancing" : "side-on", double(kmh), double(total), double(per_m));
                for (int k : { int(car_damage::kBumperF), int(car_damage::kBumperR), int(car_damage::kBonnet), int(car_damage::kBoot), int(car_damage::kWingL), int(car_damage::kWingR), int(car_damage::kDoorL), int(car_damage::kDoorR) }) {
                    const bool gone = (D.st.lost >> k) & 1;
                    off += gone ? 1 : 0;
                    if (!D.pc.has[k]) std::printf("    -  ");
                    else std::printf("  %3.0f%s ", double(100.0f * D.st.hp[k] / car_damage::piece_hp(k)), gone ? "*" : " ");
                }
                std::printf("   %d     (%d)\n", off, off_hit);
                if (per_m != car_damage::kHpPerMetre) continue;
                // (round 5: a head-on at 60 costs any car the bumper, the bonnet, the wings at most - not a short car's doors)
                if (way == 0 && kmh > 45.0f) for (int k : { int(car_damage::kDoorL), int(car_damage::kDoorR), int(car_damage::kBoot), int(car_damage::kBumperR) }) CHECK(((D.st.lost >> k) & 1) == 0);
                if (std::string(dir) != "saloon") continue;
                // (round 5: side-on at 60 the struck side's door and wing come off, and nothing else)
                if (way == 2 && kmh > 45.0f) CHECK(D.st.lost == uint16_t((1u << car_damage::kDoorR) | (1u << car_damage::kWingR)));
                // (round 6: the far side barely marked - under 10 %; at 30 km/h head-on the wings only scratched - over 80 % left)
                if (way == 2 && kmh > 45.0f) for (int k : { int(car_damage::kDoorL), int(car_damage::kWingL) }) CHECK(D.st.hp[k] >= 0.9f * car_damage::piece_hp(k));
                if (way == 0 && kmh < 45.0f) for (int k : { int(car_damage::kWingL), int(car_damage::kWingR) }) CHECK(D.st.hp[k] >= 0.8f * car_damage::piece_hp(k));
                // (the game's rate: a 60 km/h head-on costs a big share and leaves the car whole; 30 km/h costs little; side-on the
                //  struck side (+x, the right) pays and the far side and the ends keep their pieces)
                if (way == 0 && kmh > 45.0f) { CHECK(off >= 2); CHECK(off <= 4); }
                if (way == 0 && kmh < 45.0f) CHECK(off <= 1);
                if (way == 2) for (int k : { int(car_damage::kBumperF), int(car_damage::kBumperR), int(car_damage::kBoot), int(car_damage::kWingL), int(car_damage::kDoorL) }) CHECK(((D.st.lost >> k) & 1) == 0);
            }
            CHECK(w.finite);
        }
}

TEST_CASE("along another car's side: the friction of a car-to-car contact", "[car_hits][car_scrape]") {
    // (the contact the physics gives the driven cage against another car's boxes - physics_world.cpp CageWorld::collide
    //  gives it a friction of its own; car_crash's blow has its own friction besides. A standing car's side as a wall.)
    std::printf("\n[car_hits] along a standing car's side (30 deg)   friction | speed along kept  spin rad/s  tilt deg  bounce\n");
    for (float kmh : { 30.0f, 60.0f })
        for (float fr : { 0.25f, 0.10f }) {
            const WallHit r = wall_hit("saloon", 1, kmh, 0, nullptr, nullptr, nullptr, fr);
            std::printf("[car_hits] saloon at %2.0f km/h                        %.2f   |      %.2f            %.2f       %5.1f     %.2f\n", double(kmh), double(fr), double(r.along), double(r.spin), double(r.tilt), double(r.e));
            CHECK(r.finite);
            CHECK(r.along > 0.6f);
        }
}

TEST_CASE("a wall's blow where the game deals it: the nose's outline, the bumper line", "[car_hits][car_hp]") {
    // (2026-12-05 review: car_damage.cpp deals one blow a crash from the driven car's contacts, moved out to the body's
    //  outline. The contacts sit on the cage's nodes, 0.85 m up and 0.25 m inside a jeep's bumper: dealt there, a wall at
    //  60 km/h only marked the bumper the rounds' blow tears off - "the blow's own hit alone" in the table above.)
    const char* dir = "jeep";
    const Built B = build(dir);
    std::printf("\n[car_hits] a jeep's nose into a wall at 60 km/h, the blow dealt at height y: pieces off\n");
    int off_at[3] = { 0, 0, 0 };
    const float ys[3] = { 0.5f, 0.6f, 0.85f };
    for (int i = 0; i < 3; ++i) {
        Damage D = damage_of(B, dir);
        car_damage::hit(D.st, D.pc, glm::vec3(-0.33f, ys[i], B.lo.z), glm::vec3(0.0f, 0.0f, 1.0f), 14.8f, 0.4f, 1.0f, false);
        if (i==2) CHECK(D.st.lost==uint16_t(1u<<car_damage::kGrille));
        if (i==1) CHECK((D.st.lost&(1u<<car_damage::kBumperF))!=0);
        for (int k = 1; k < car_damage::kPieces; ++k) off_at[i] += (D.st.lost >> k) & 1;
        std::printf("[car_hits]   y %.2f   off %d  (front bumper %s)\n", double(ys[i]), off_at[i], (D.st.lost >> car_damage::kBumperF) & 1 ? "off" : "on");
    }
    CHECK(off_at[1] >= 1);      // (at the bumper line, where the game deals it now, the bumper comes off)
    CHECK(off_at[2] == 1);      // A higher strike takes only the grille and leaves the bumper attached.
}

TEST_CASE("A peer's predicted response stays local and uses relative speed", "[softpair][prediction]") {
    const auto car=build("jeep");
    auto d=car.p.d;
    d.cage=true;
    d.cage_nodes=car.p.nodes;
    d.cage_beams=car.p.beams;
    const auto half=.5f*(car.hi-car.lo);
    const PhysicsWorld::StaticBox box{.5f*(car.hi+car.lo),half};
    d.boxes.push_back(box);
    PhysicsWorld world;
    const PhysicsWorld::StaticBox floor{{0,-1,0},{24,1,24}};
    world.add_static_boxes(&floor,1);
    world.vehicle_create(d);
    REQUIRE(world.vehicle_is_cage());
    PhysicsWorld::CarBody peer{73,glm::mat4(1),&box,1};
    peer.driver=9;
    peer.body[3].z=2*half.z+.08f;
    peer.velocity.z=-20;
    bool impact=false, correction=false;
    SECTION("a moving peer strikes a stationary player") { impact=true; }
    SECTION("the first packet after a stall is already two metres inside") {
        impact=true;
        const car_crash::Box local{{0,0},{1,0},{0,1},half.x,half.z};
        auto remote=local;
        remote.c.y=2*half.z-2;
        const auto shift=car_crash::peer_contact_shift(local,remote,{0,2*half.z+1},{0,-20},false);
        REQUIRE(shift.y > 1.94f);
        peer.body[3].z=remote.c.y+shift.y;
    }
    SECTION("the same closing speed in the next lane misses") { peer.body[3].x=2*half.x+.5f; }
    SECTION("a peer corrects its position before contact") { correction=true; }
    std::vector<PhysicsWorld::CarPush> pushes;
    std::vector<PhysicsWorld::VehicleContact> hits;
    float peak=0;
    for (int i=0;i<16;++i) {
        if (correction && i==0) peer.body[3].z+=.55f;
        if (correction && i==1) peer.body[3].x=2*half.x+.5f;
        world.vehicle_set_cars(&peer,1,kDt);
        CHECK_FALSE(world.vehicle_start_pair(73,d,peer.body,peer.velocity,0,nullptr));
        const auto com=glm::vec3(peer.body[3])+glm::vec3(0,d.com_height,box.center.z);
        REQUIRE(world.vehicle_car_crash(73,d.mass,d.mass*(half.x*half.x+half.z*half.z)/3.f,
            com,peer.velocity,0,peer.body,.18f,half.x,half.z));
        world.step(kDt);
        world.vehicle_take_car_pushes(pushes);
        REQUIRE(pushes.empty());
        world.vehicle_take_contacts(hits);
        for (const auto& hit:hits) if (hit.other_car==74) peak=std::max(peak,hit.closing);
        peer.body[3].z+=kDt*peer.velocity.z;
    }
    PhysicsWorld::VehicleState s;
    REQUIRE(world.vehicle_state(s));
    CAPTURE(peak,s.velocity.z);
    if (impact) {
        glm::mat4 predicted(1);
        glm::vec2 velocity(0);
        REQUIRE(world.vehicle_partner_motion(peer.key,predicted,velocity));
        CHECK(velocity.y > -18.f);
        CHECK(predicted[3].z > peer.body[3].z);
        // Keep receiving the pre-impact velocity for two more missed packets.
        for (int i=0; i<10; ++i) {
            world.vehicle_set_cars(&peer,1,kDt);
            world.step(kDt);
            peer.body[3].z+=kDt*peer.velocity.z;
        }
        REQUIRE(world.vehicle_partner_motion(peer.key,predicted,velocity));
        CHECK(predicted[3].z > peer.body[3].z);
        for (int i=0; i<6; ++i) world.vehicle_set_cars(&peer,1,kDt);
        CHECK_FALSE(world.vehicle_partner_motion(peer.key,predicted,velocity));
        CHECK(peak > 18);
        CHECK(peak < 22);
        CHECK(s.velocity.z < -2);
        CHECK(s.velocity.z > -17);
    } else {
        CHECK(peak < .5f);
        CHECK(std::abs(s.velocity.z) < .5f);
    }
    // A disconnected driver must not leave a local plate behind.
    world.vehicle_set_cars(nullptr,0,kDt);
    CHECK_FALSE(world.vehicle_car_crash(73,d.mass,3000,{},peer.velocity,0,peer.body,.18f));
    peer.driver=0;
    world.vehicle_set_cars(&peer,1,kDt);
    REQUIRE(world.vehicle_start_pair(73,d,peer.body,{},0,nullptr));
}

TEST_CASE("A delayed peer crosses the correct face without catching a near miss", "[prediction][softpair]") {
    const car_crash::Box local{{0,0},{1,0},{0,1},1,2};
    auto remote=local;
    remote.c={.2f,-5.f};
    auto shift=car_crash::peer_contact_shift(local,remote,{.2f,6.f},{0,-50},false);
    CHECK(shift.x==0);
    CHECK(shift.y==Catch::Approx(8.975f).margin(.005));
    remote.c.x=2.1f;
    CHECK(car_crash::peer_contact_shift(local,remote,{2.1f,6.f},{0,-50},false)==glm::vec2(0));
    remote.c={0,-5.f};
    CHECK(car_crash::peer_contact_shift(local,remote,{0,6.f},{0,-50},true)==glm::vec2(0));
    remote.c={0,2.f};
    shift=car_crash::peer_contact_shift(local,remote,remote.c,{0,-20},false);
    CHECK(shift.y==Catch::Approx(1.975f).margin(.005));
}

TEST_CASE("A peer continuing under throttle cannot push through a confirmed contact", "[softpair][prediction]") {
    const auto car=build("jeep");
    auto d=car.p.d;
    d.cage=true;
    d.cage_nodes=car.p.nodes;
    d.cage_beams=car.p.beams;
    const auto half=.5f*(car.hi-car.lo);
    const PhysicsWorld::StaticBox box{.5f*(car.hi+car.lo),half};
    d.boxes.push_back(box);
    PhysicsWorld world;
    const PhysicsWorld::StaticBox floor{{0,-1,0},{50,1,50}};
    world.add_static_boxes(&floor,1);
    world.vehicle_create(d);
    REQUIRE(world.vehicle_is_cage());
    PhysicsWorld::CarBody peer{73,glm::mat4(1),&box,1};
    peer.driver=9;
    float z=2*half.z+.06f, worst=0, fastest=0;
    for (int i=0;i<200;++i) {
        PhysicsWorld::VehicleState s;
        REQUIRE(world.vehicle_state(s));
        // The sender receives its own impact, then continues on the throttle.
        peer.velocity.z=i<6 ? -20.f : -10.f;
        const float gap=z-s.body[3].z-2*half.z;
        worst=std::min(worst,gap);
        peer.peer_offset={0,std::max(0.f,-gap-.025f)};
        peer.body[3].z=z+peer.peer_offset.y;
        world.vehicle_set_cars(&peer,1,kDt);
        if (gap<.15f) {
            const auto com=glm::vec3(peer.body[3])+glm::vec3(0,d.com_height,box.center.z);
            REQUIRE(world.vehicle_car_crash(73,d.mass,d.mass*(half.x*half.x+half.z*half.z)/3.f,
                com,peer.velocity,0,peer.body,.15f,half.x,half.z));
        }
        world.step(kDt);
        fastest=std::max(fastest,glm::length(s.velocity));
        z+=peer.velocity.z*kDt;
    }
    CAPTURE(worst,fastest);
    CHECK(worst>-.95f);
    CHECK(fastest>7);
    CHECK(fastest<17);
}


TEST_CASE("A predicted peer participates in the group without transferring ownership","[softpair][authority]") {
    const auto model=build("jeep");
    auto d=model.p.d;
    d.cage=true;
    d.cage_nodes=model.p.nodes;
    d.cage_beams=model.p.beams;
    const auto half=.5f*(model.hi-model.lo);
    const PhysicsWorld::StaticBox box{.5f*(model.hi+model.lo),half};
    d.boxes.push_back(box);
    PhysicsWorld world;
    const PhysicsWorld::StaticBox floor{{0,-1,0},{32,1,32}};
    world.add_static_boxes(&floor,1);
    world.vehicle_create(d);
    PhysicsWorld::CarBody peer{42,glm::mat4(1),&box,1};
    peer.driver=9;
    peer.body[3].z=2*half.z+.08f;
    peer.velocity.z=-20;
    world.vehicle_set_cars(&peer,1,kDt);
    REQUIRE_FALSE(world.vehicle_start_pair(42,d,peer.body,peer.velocity,0,nullptr,{},8));
    REQUIRE(world.vehicle_start_pair(42,d,peer.body,peer.velocity,0,nullptr,{},9));
    SECTION("late correction of a near miss retires the predicted body") {
        peer.body[3].x=5;
        world.vehicle_set_cars(&peer,1,kDt);
        CHECK_FALSE(world.vehicle_in_pair(42));
    }
    SECTION("a change of driver cancels the previous contact") {
        peer.driver=17;
        world.vehicle_set_cars(&peer,1,kDt);
        CHECK_FALSE(world.vehicle_in_pair(42));
    }
    SECTION("a rejected isolated contact restores spring motion and discards unpublished damage") {
        REQUIRE(world.vehicle_pending_hit());
        PhysicsWorld::PeerDamage marks;
        std::vector<PhysicsWorld::VehicleContact> contacts;
        for (int i=0;i<16;++i) {
            world.step(kDt);
            world.vehicle_take_contacts(contacts,&marks);
            REQUIRE(marks.dents.empty());
            REQUIRE(marks.strength==0);
        }
        PhysicsWorld::VehicleState s;
        REQUIRE(world.vehicle_state(s));
        REQUIRE(s.velocity.z < -2);
        REQUIRE(world.vehicle_pending_hit());
        world.vehicle_confirm_crash(42,8,7,.035f,{},0,true);
        REQUIRE(world.vehicle_pending_hit());
        world.vehicle_confirm_crash(42,9,7,.035f,{},0,true);
        CHECK_FALSE(world.vehicle_pending_hit());
        CHECK_FALSE(world.vehicle_in_pair(42));
        REQUIRE(world.vehicle_state(s));
        CHECK(std::abs(s.velocity.z)<.25f);
        world.vehicle_take_contacts(contacts,&marks);
        CHECK(marks.dents.empty());
        CHECK(marks.strength==0);
    }
    auto add_second=[&](float x,float z,float speed) {
        auto other=peer;
        other.key=77;
        other.driver=11;
        other.body[3].x=x;
        other.body[3].z=z;
        other.velocity.z=speed;
        const PhysicsWorld::CarBody cars[]={peer,other};
        world.vehicle_set_cars(cars,2,kDt);
        REQUIRE(world.vehicle_start_pair(77,d,other.body,other.velocity,0,nullptr,{},11));
        REQUIRE(world.vehicle_pending_hit());
        return other;
    };
    SECTION("an unstruck bystander can arrive and leave without committing a prediction") {
        for (int i=0;i<5;++i) world.step(kDt);
        add_second(5,0,0);
        world.step(kDt);
        world.vehicle_set_cars(&peer,1,kDt);
        REQUIRE(world.vehicle_pending_hit());
        for (int i=0;i<10;++i) world.step(kDt);
        world.vehicle_confirm_crash(42,9,7,.035f,{},0,true);
        REQUIRE_FALSE(world.vehicle_pending_hit());
        CHECK_FALSE(world.vehicle_in_pair(42));
        PhysicsWorld::VehicleState s;
        REQUIRE(world.vehicle_state(s));
        CHECK(std::abs(s.velocity.z)<.25f);
    }
    SECTION("the first physical impact can come from the second admitted driver") {
        // Give the first car a few more ticks to reach this bumper.
        world.vehicle_set_cars(nullptr,0,kDt);
        peer.body[3].z+=.7f;
        world.vehicle_set_cars(&peer,1,kDt);
        REQUIRE(world.vehicle_start_pair(42,d,peer.body,peer.velocity,0,nullptr,{},9));
        add_second(0,-2*half.z-.01f,30);
        for (int i=0;i<16;++i) world.step(kDt);
        REQUIRE(world.vehicle_pending_hit());
        world.vehicle_confirm_crash(77,11,7,.035f,{},0,true);
        REQUIRE_FALSE(world.vehicle_pending_hit());
        CHECK_FALSE(world.vehicle_in_pair(77));
        CHECK(world.vehicle_in_pair(42));
        PhysicsWorld::VehicleState s;
        REQUIRE(world.vehicle_state(s));
        CHECK(s.velocity.z < -2);
    }
    SECTION("clearing a rear hit preserves a separate frontal impact and its damage") {
        const auto other=add_second(0,-2*half.z-.35f,17);
        PhysicsWorld reference;
        reference.add_static_boxes(&floor,1);
        reference.vehicle_create(d);
        reference.vehicle_set_cars(&other,1,kDt);
        REQUIRE(reference.vehicle_start_pair(77,d,other.body,other.velocity,0,nullptr,{},11));
        std::vector<double> cost;
        for (int i=0;i<16;++i) {
            world.step(kDt);
            cost.push_back(world.vehicle_take_cage_ms());
            reference.step(kDt);
            REQUIRE(world.vehicle_pending_hit());
        }
        if (std::getenv("VIBE_LOG_CRASH4")) {
            std::sort(cost.begin(),cost.end());
            std::printf("[trial] three drivers, median %.3f ms, peak %.3f ms\n",cost[8],cost.back());
        }
        // The confirmation for the other end arrives before the clearance.
        for (auto* p:{&world,&reference}) p->vehicle_confirm_crash(77,11,8,.09f,{0,8*d.mass},0,false);
        REQUIRE(world.vehicle_pending_hit());
        world.vehicle_confirm_crash(42,9,7,.035f,{},0,true);
        REQUIRE_FALSE(world.vehicle_pending_hit());
        CHECK_FALSE(world.vehicle_in_pair(42));
        CHECK(world.vehicle_in_pair(77));
        PhysicsWorld::VehicleState s, expected;
        REQUIRE(world.vehicle_state(s));
        REQUIRE(reference.vehicle_state(expected));
        REQUIRE(expected.velocity.z > 2);
        CHECK(glm::distance(s.velocity,expected.velocity)<.01f);
        // The rejected rear strike must not change ride height, even
        // when the horizontal position correction reaches its cap.
        CHECK(std::abs(s.body[3].y-expected.body[3].y)<.001f);
        std::vector<glm::vec3> nodes, control;
        REQUIRE(world.vehicle_cage_nodes(nodes));
        REQUIRE(reference.vehicle_cage_nodes(control));
        REQUIRE(nodes.size()==control.size());
        for (size_t i=1;i<nodes.size();++i)
            CHECK(glm::distance(nodes[i]-nodes[0],control[i]-control[0])<.001f);
        PhysicsWorld::PeerDamage marks, expected_marks;
        std::vector<PhysicsWorld::VehicleContact> contacts;
        world.vehicle_take_contacts(contacts,&marks);
        reference.vehicle_take_contacts(contacts,&expected_marks);
        CHECK(marks.strength>0);
        CHECK(marks.strength==Catch::Approx(expected_marks.strength));
        CHECK(marks.dents.size()==expected_marks.dents.size());
        world.vehicle_take_contacts(contacts,&marks);
        CHECK(marks.strength==0);
        CHECK(marks.dents.empty());
        for (int i=0;i<18;++i) {
            world.step(kDt);
            reference.step(kDt);
        }
        REQUIRE(world.vehicle_state(s));
        REQUIRE(reference.vehicle_state(expected));
        CHECK(glm::distance(s.velocity,expected.velocity)<.1f);
    }
    SECTION("a fourth driver ends the extra history without dropping any live chassis") {
        const auto other=add_second(5,0,0);
        auto fourth=other;
        fourth.key=99; fourth.driver=13; fourth.body[3].x=-5;
        const PhysicsWorld::CarBody cars[]={peer,other,fourth};
        world.vehicle_set_cars(cars,3,kDt);
        REQUIRE(world.vehicle_start_pair(99,d,fourth.body,fourth.velocity,0,nullptr,{},13));
        CHECK_FALSE(world.vehicle_pending_hit());
        for (unsigned key:{42,77,99}) CHECK(world.vehicle_in_pair(key));
    }
    SECTION("a fresh pose can hit again immediately after a rejected prediction") {
        for (int i=0;i<16;++i) world.step(kDt);
        world.vehicle_confirm_crash(42,9,7,.035f,{},0,true);
        REQUIRE_FALSE(world.vehicle_in_pair(42));
        PhysicsWorld::VehicleState s;
        REQUIRE(world.vehicle_state(s));
        REQUIRE(std::abs(s.velocity.z)<.25f);
        // A full group delegates a fresh approach to the finite-mass
        // proxy. It must see the same key as soon as the pose refreshes.
        peer.body[3].z=s.body[3].z+2*half.z+.04f;
        bool hit=false;
        for (int i=0;i<8;++i) {
            world.vehicle_set_cars(&peer,1,kDt);
            const auto com=glm::vec3(peer.body[3])+glm::vec3(0,d.com_height,box.center.z);
            REQUIRE(world.vehicle_car_crash(42,d.mass,d.mass*(half.x*half.x+half.z*half.z)/3.f,
                com,peer.velocity,0,peer.body,.18f,half.x,half.z));
            world.step(kDt);
            peer.body[3].z+=kDt*peer.velocity.z;
            std::vector<PhysicsWorld::VehicleContact> contacts;
            world.vehicle_take_contacts(contacts);
            for (const auto& c:contacts) if (c.other_car==43 && c.closing>5.f) hit=true;
        }
        CHECK(hit);
    }
    SECTION("a pending three-car history has a hard deadline") {
        add_second(0,-2*half.z-.35f,17);
        for (int i=0;i<16;++i) world.step(kDt);
        REQUIRE(world.vehicle_pending_hit());
        for (int i=16;i<39;++i) world.step(kDt);
        CHECK_FALSE(world.vehicle_pending_hit());
        PhysicsWorld::PeerDamage marks;
        std::vector<PhysicsWorld::VehicleContact> contacts;
        world.vehicle_take_contacts(contacts,&marks);
        CHECK(marks.strength>0);
        world.vehicle_take_contacts(contacts,&marks);
        CHECK(marks.strength==0);
    }
    SECTION("a second impulse commits the chassis before a host clearance") {
        REQUIRE(world.vehicle_pending_hit());
        world.vehicle_push({d.mass,0,0});
        CHECK_FALSE(world.vehicle_pending_hit());
    }
    SECTION("a confirmation releases permanent damage once") {
        for (int i=0;i<16;++i) world.step(kDt);
        REQUIRE(world.vehicle_pending_hit());
        world.vehicle_confirm_crash(42,9,17,.10f,{0,-10*d.mass},0,false);
        REQUIRE_FALSE(world.vehicle_pending_hit());
        PhysicsWorld::PeerDamage marks;
        std::vector<PhysicsWorld::VehicleContact> contacts;
        world.vehicle_take_contacts(contacts,&marks);
        CHECK(marks.strength>0);
        world.vehicle_take_contacts(contacts,&marks);
        CHECK(marks.strength==0);
    }
    SECTION("full contact and a repeated host decision") {
        std::vector<PhysicsWorld::CarPush> pushes;
        std::vector<PhysicsWorld::VehicleContact> contacts;
        float speed=0;
        for (int i=0;i<34;++i) {
            world.step(kDt);
            world.vehicle_take_car_pushes(pushes);
            REQUIRE(pushes.empty());
            world.vehicle_take_contacts(contacts);
            for (const auto& c:contacts) if (c.other_car==43) speed=std::max(speed,c.closing);
            peer.body[3].z+=kDt*peer.velocity.z;
            world.vehicle_set_cars(&peer,1,kDt);
            if (i==13 || i==14) world.vehicle_confirm_crash(42,9,17,.10f,{0,-10*d.mass},0,false);
        }
        PhysicsWorld::VehicleState s;
        REQUIRE(world.vehicle_state(s));
        REQUIRE(speed>12);
        CHECK(s.velocity.z < -5);
        CHECK(s.velocity.z > -15);
        world.vehicle_set_cars(nullptr,0,kDt);
        CHECK_FALSE(world.vehicle_in_pair(42));
    }
}


TEST_CASE("A temporary cage keeps pitch and roll, and a couple has a moment without net impulse","[softpair][authority]") {
    const auto model=build("jeep");
    cage_car::Car c;
    c.init(model.p,glm::mat4(1));
    c.start_motion({1,3,7},-.4f,{1.7f,-.5f});
    CHECK(glm::distance(c.angular_velocity(),glm::vec3(1.7f,-.4f,-.5f))<.001f);
    CHECK(glm::distance(c.velocity(),glm::vec3(1,3,7))<.001f);
    cage_car::Car::PairStats s;
    s.exchange({0,0,500},{1,0,0},{1,0,0});
    s.exchange({0,0,-500},{-1,0,0},{-1,0,0});
    CHECK(s.transfer==glm::vec3(0));
    CHECK(s.moment_a.y==1000);
    CHECK(s.moment_b.y==-1000);
}

TEST_CASE("A corner can enter and leave between samples on a high speed sweep","[crash][authority]") {
    const car_crash::Box a{{0,0},{1,0},{0,1},1,2};
    auto b=a;
    // The overlap lasts only 0.0002 seconds at the corner.
    b.c={-10,-3.601f};
    const auto t=car_crash::time_of_impact(a,{0,0},b,{20,-.997f},1.f);
    REQUIRE(t==Catch::Approx(.4f).margin(1.e-6f));
    b.c.y=-3.602f;
    CHECK(car_crash::time_of_impact(a,{0,0},b,{20,-.997f},1.f)<0);
}

#include "car_dynamics_cases.inl"

// (2026-12-28, the owner: "issue in the tunnel, the car is jumping") The shape under a car keeps 256 steps of height for a block of samples: with
// a mountain of 300 m in the same block of 16 m, the road's floor stood up to half a metre off.
TEST_CASE("the ground under a car is as flat beside a mountain as anywhere", "[vehicle][ground]") {
    using namespace vehicle_ground;
    PhysicsWorld world;
    PhysicsWorld::VehicleDesc d;
    world.vehicle_create(d);
    const float road = 406.0f;
    std::vector<float> grid(size_t(samples) * size_t(samples));
    for (int j = 0; j < samples; ++j) for (int i = 0; i < samples; ++i) {
        const float x = -half_extent + spacing * float(i), z = -half_extent + spacing * float(j);
        grid[size_t(j) * size_t(samples) + size_t(i)] = std::abs(x) < 7.0f ? road + 0.03f * z : road + 300.0f + 0.5f * z + 0.7f * x;
    }
    world.vehicle_set_ground(std::move(grid), samples, glm::vec2(-half_extent), spacing);
    float most = 0.0f; int n = 0;
    for (float z = -100.0f; z < 100.0f; z += 0.7f) for (const float x : { -3.0f, -0.9f, 0.4f, 2.8f }) {
        const auto hit = world.raycast_static({ x, road + 6.0f, z }, { 0.0f, -1.0f, 0.0f }, 12.0f);
        if (!hit.hit) continue;
        ++n; most = std::max(most, std::abs(hit.position.y - (road + 0.03f * z)));
    }
    INFO("off by " << most << " m at the most");
    CHECK(n > 1000); CHECK(most < 0.02f);
}
