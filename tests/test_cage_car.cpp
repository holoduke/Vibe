// The cage-driven car's integrator (src/engine/cage_car.h): it stands, stays whole with stiff beams
// and stiff springs at large steps, survives a hard blow, drives and turns the right way, sleeps.
#include "engine/cage_car.h"
#include "engine/car_damage.h"
#include "engine/car_landing.h"
#include "engine/traction.h"

#include <catch2/catch_test_macros.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace vibe;

namespace {
// A flat floor at y = 0: the body's points that reach under it touch it.
struct Floor : cage_car::World {
    void collide(const cage_car::Car& car, std::vector<cage_car::Contact>& out) override {
        for (const glm::vec3& x : car.nodes_world())
            if (x.y < 0.03f) { cage_car::Contact c; c.p = x; c.q = glm::vec3(x.x, 0.0f, x.z); c.n = glm::vec3(0, 1, 0); c.friction = 0.6f; out.push_back(c); }
    }
    bool ray(glm::vec3 from, glm::vec3 dir, float len, float& t, glm::vec3& n) override {
        if (dir.y >= -1e-4f || from.y < 0.0f) return false;
        t = from.y / -dir.y; n = glm::vec3(0, 1, 0);
        return t <= len;
    }
};
cage_car::Params params(float chassis_k, float hz, float damping) {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= 10; ++i) for (int j = 0; j <= 6; ++j) for (int k = 0; k <= 22; ++k)
        if (i == 0 || i == 10 || j == 0 || j == 6 || k == 0 || k == 22)
            pts.push_back({ -0.9f + 0.18f * float(i), 0.2f + 0.2333f * float(j), -2.2f + 0.2f * float(k) });
    const car_damage::Cage cage = car_damage::build_cage(pts.data(), pts.size(), { -0.9f, 0.2f, -2.2f }, { 0.9f, 1.6f, 2.2f });
    cage_car::Params p;
    p.nodes = cage.rest;
    for (const auto& b : cage.beams) p.beams.push_back({ b.a, b.b });
    p.chassis_k = chassis_k;
    auto& d = p.d;
    d.mass = 1400.0f; d.gravity = 14.2f; d.com_height = 0.55f; d.front_weight = 0.52f;
    d.wheel_pos[0] = { -0.8f, 0.35f, -1.4f }; d.wheel_pos[1] = { 0.8f, 0.35f, -1.4f };
    d.wheel_pos[2] = { -0.8f, 0.35f, 1.4f };  d.wheel_pos[3] = { 0.8f, 0.35f, 1.4f };
    d.wheel_radius = 0.35f; d.suspension_rest = 0.30f; d.suspension_travel_up = 0.12f; d.suspension_travel_down = 0.10f;
    d.suspension_hz = hz; d.suspension_damping = damping; d.antiroll = 6000.0f;
    d.engine_torque = 400.0f; d.engine_max_rpm = 6500.0f; d.final_drive = 3.9f;
    d.bump_stop = 1.0f;
    return p;
}
float run(cage_car::Car& car, Floor& f, float seconds, float dt) {
    float worst = 0.0f;
    for (float t = 0.0f; t < seconds; t += dt) { car.step(dt, f); worst = std::max(worst, car.max_beam_strain()); }
    return worst;
}
}  // namespace

TEST_CASE("Rail bending conserves momentum and cannot drive a saved fold open", "[cage_car][railbend]") {
    using car_structure::RailBend;
    RailBend bend;
    glm::vec3 old[9]{},x[9]{};
    float inv[9]{};
    inv[0]=1.f/18; inv[4]=1.f/41; inv[8]=1.f/25;
    old[0]={-.7f,0,0}; old[8]={1,0,0};
    bend.init(old[0],old[4],old[8],1);
    CHECK(bend.damage(RailBend::turn({0,0,-1},{0,0,0},{0,0,.4f}))==0);
    CHECK(bend.damage(.6f)>bend.damage(.18f));
    x[0]=old[0]; x[4]={0,.09f,.05f}; x[8]=old[8];
    const glm::vec3 before=x[4];
    const auto turn=RailBend::turn(x[0],x[4],x[8]);
    CHECK(bend.solve(old+4,x+4,inv+4,.08f)>0);
    CHECK(RailBend::turn(x[0],x[4],x[8])<turn);
    const auto a=(x[0]-old[0])/inv[0],b=(x[4]-before)/inv[4],c=(x[8]-old[8])/inv[8];
    CHECK(glm::length(a+b+c)<.00001f);
    CHECK(glm::length(glm::cross(old[0],a)+glm::cross(before,b)+glm::cross(old[8],c))<.00001f);
    for (int i:{0,4,8}) old[i]=x[i];
    bend.solve(old+4,x+4,inv+4,.08f);
    for (int i:{0,4,8}) CHECK(old[i]==x[i]);
    bend.init(old[0],old[4],old[8],1);
    CHECK(bend.damage(RailBend::turn(old[0],old[4],old[8]))==0);
}

TEST_CASE("Stays buckle irreversibly and torn pickups exert no spring impulse", "[cage_car][stint]") {
    const auto p=params(1200000,2,.7f);
    auto stays=car_structure::reinforcements(p.d.structure,p.nodes,p.nodes.size());
    REQUIRE(stays.size()==12);
    for (auto& stay:stays) {
        stay.yield(.82f*stay.original);
        CHECK(stay.rest<stay.original);
        CHECK_FALSE(stay.torn);
        stay.yield(1.34f*stay.original);
        CHECK(stay.torn);
        glm::vec3 a(0),b(stay.original,0,0);
        stay.solve(.5f*b,a,b,1,1,1);
        CHECK(a==glm::vec3(0));
    }
}

TEST_CASE("Camber loads one shoulder and tyre service preserves bent suspension", "[cage_car][stint]") {
    cage_car::Corner corner;
    for (int i=0;i<2400;++i) corner.advance(.01f,300,3000,40,false,1,.08f,1);
    CHECK(corner.band(0)>corner.band(2));
    CHECK(corner.carcass>24);
    CHECK(corner.carcass<corner.tread);
    auto p=params(1200000,2,.7f);
    cage_car::Car car;
    car.init(p,glm::mat4(1));
    PhysicsWorld::WheelFit fit[4]{};
    fit[0].history=corner; fit[0].history.rod=.75f; fit[0].history.spot.seed(4);
    const float grip[4]={1,1,1,1},drag[4]{};
    car.set_surface(grip,drag,fit);
    TrackSetup setup; setup.active=true; setup.psi=28;
    Stint read;
    car.track_setup(setup,0,&read);
    CHECK(read.tyre[0].flat_mm==4);
    car.tyre_service();
    car.track_setup(setup,0,&read);
    CHECK(read.tyre[0].flat_mm==0);
    CHECK(read.tyre[0].wear==0);
    CHECK(read.tyre[0].psi==28);
    CHECK(car.corner(0).rod==.75f);
}

TEST_CASE("A rebuilt car starts on its saved tyres without the previous car's motion", "[cage_car][arch]") {
    const auto p=params(1200000,2,.7f);
    cage_car::Car car;
    Floor floor;
    car.init(p,glm::mat4(1));
    car.start_motion({0,0,-15},0);
    car.wheel_off(1);
    car.input(1,1,0,0,1);
    car.step(1.f/120.f,floor);
    REQUIRE(std::abs(car.wheel(0).spin)>1);
    car.init(p,glm::mat4(1));
    CHECK_FALSE(car.wheel_is_off(1));
    CHECK(car.wheel(0).spin==0);
    car.step(1.f/120.f,floor);
    CHECK(std::abs(car.wheel(0).spin)<.1f);
    PhysicsWorld::WheelFit fit[4]{};
    fit[0].flat=true;
    fit[0].history.failures=WheelHistory::burst;
    fit[0].history.pressure=0;
    fit[1].flat=true; // just punctured, still at road pressure
    const float grip[]{1,1,1,1},drag[4]{};
    car.set_surface(grip,drag,fit);
    CHECK(std::abs(car.rolling_scale(0)-.72f)<.001f);
    CHECK(car.rolling_scale(1)==1);
}

TEST_CASE("Arch contact spends rotation on shoulder wear and releases as the tyre deflates", "[cage_car][arch]") {
    using cage_car::Corner;
    Corner tyre;
    constexpr float load=4000.f,r=.32f,dt=1.f/120.f;
    const auto torque=[&](float bump,float steer) {return tyre.arch_torque(.65f,load,r,bump,steer);};
    const float nominal=torque(0,0);
    CHECK(nominal>0);
    CHECK(torque(-1,0)<nominal);
    CHECK(torque(1,0)>nominal);
    CHECK(torque(0,.35f)>nominal);
    CHECK(torque(0,-.35f)==torque(0,.35f));
    CHECK(tyre.arch_torque(0,load,r,1,.6f)==0);
    CHECK(Corner::spin_work(1,10,0)==50.f);
    CHECK(Corner::spin_work(1,-10,0)==50.f);
    CHECK(Corner::spin_work(1,0,0)==0.f);
    // At a steady wheel speed an external drive replaces the work lost
    // to the sharp lip. There is no road slip and no brake heat.
    for (int i=0;i<7200 && !(tyre.failures & WheelHistory::burst);++i)
        tyre.advance(dt,0,load,0,false,1,0,0,nominal*80.f*dt);
    REQUIRE(tyre.failures & WheelHistory::burst);
    CHECK(tyre.band(2)>tyre.band(0));
    CHECK(tyre.disc==24);
    for (int i=0;i<30;++i) tyre.advance(dt,0,load,0,false);
    CHECK(tyre.pressure==0);
    CHECK(torque(0,0)<nominal);
    CHECK(tyre.valid());
}

TEST_CASE("Pressure controls grip continuously through a puncture", "[cage_car][arch]") {
    cage_car::Corner tyre;
    float grip=tyre.traction();
    for (int i=0;i<30;++i) {
        tyre.advance(1.f/120.f,0,4000,0,true);
        const float next=tyre.traction();
        CHECK(next<=grip);
        CHECK(grip-next<.05f);
        grip=next;
    }
    CHECK(std::abs(grip-.45f)<.001f);
    CHECK(tyre.deflation()==1);
}

TEST_CASE("Lock-ups at different angles wear separate parts of the tread", "[cage_car][stint]") {
    FlatSpot flat;
    auto lock=[&](float work){ flat.step(.01f,0,24,.34f,work,4000); };
    auto turn=[&](float turns){ flat.rotate(.1f,turns*62.831853f); };
    lock(10400);
    const float first=flat.loss();
    REQUIRE(first>0);
    turn(.5f);
    CHECK(flat.loss()==0);
    lock(5200);
    CHECK(std::abs(flat.loss()-.5f*first)<1e-7f);
    turn(-.5f);
    CHECK(std::abs(flat.loss()-first)<1e-7f);
    lock(10400);
    CHECK(std::abs(flat.loss()-2*first)<1e-7f);
    turn(.25f);
    CHECK(flat.loss()==0);
    flat.step(.1f,90,25,.34f,10000,4000);
    CHECK(flat.peak==1.f);
    CHECK(flat.valid());
    flat.phase=FlatSpot::sectors;
    CHECK_FALSE(flat.valid());
}

TEST_CASE("Only compression past the hard stop can cost damping", "[cage_car][strut]") {
    using car_landing::overload_stroke;
    car_landing::Rule rule;
    CHECK(overload_stroke(rule,14,.2f,.15f,.15f)==0);
    CHECK(overload_stroke(rule,14,.1f,.12f,.15f)==0);
    CHECK(overload_stroke(rule,14,.1f,.1f,.15f)==0);
    CHECK(overload_stroke(rule,rule.arm_free,.2f,.1f,.15f)==0);
    const float stroke=overload_stroke(rule,14,.2f,.1f,.15f);
    REQUIRE(stroke>0);
    CHECK(stroke<.05f);
    cage_car::Corner corner,split,heavy;
    corner.bottom_out(stroke*32000,4000,.12f,.33f);
    split.bottom_out(overload_stroke(rule,14,.2f,.12f,.15f)*32000,4000,.12f,.33f);
    split.bottom_out(overload_stroke(rule,14,.12f,.1f,.15f)*32000,4000,.12f,.33f);
    heavy.bottom_out(stroke*64000,8000,.12f,.33f);
    CHECK(std::abs(corner.strut-split.strut)<1e-6f);
    CHECK(heavy.strut==corner.strut);
    const float old=corner.strut;
    corner.bottom_out(stroke*32000,4000,.12f,.33f);
    CHECK(corner.strut>old);
    CHECK(corner.strut<old*2);
    CHECK(corner.failures==0);
    CHECK(corner.valid());
    rule.on=false;
    CHECK(overload_stroke(rule,14,.2f,.1f,.15f)==0);
}

TEST_CASE("A rebuilt car rebounds harder on damaged struts", "[cage_car][strut]") {
    const auto p=params(3e7f,1.8f,.65f);
    auto rebound=[&](float damage) {
        cage_car::Car car;
        car.init(p,glm::mat4(1));
        PhysicsWorld::WheelFit fit[4]{};
        for (auto& f:fit) f.history.strut=damage;
        const float grip[]{1,1,1,1},drag[4]{};
        car.set_surface(grip,drag,fit);
        Floor floor;
        run(car,floor,1,1.f/120.f);
        car.start_motion({0,-1.5f,0},0);
        float bounce=0;
        for (int i=0;i<60;++i) {
            car.step(1.f/120.f,floor);
            bounce=std::max(bounce,car.velocity().y);
        }
        REQUIRE(car.finite());
        CHECK(car.corner(0).strut==damage);
        return bounce;
    };
    const float healthy=rebound(0),worn=rebound(.6f);
    std::printf("[strut] rebound %.3f -> %.3f m/s\n",double(healthy),double(worn));
    CHECK(worn>healthy*1.35f);
}

TEST_CASE("Tyre changes restore setup pressure on a sleeping car without mending its struts", "[cage_car][strut][stint]") {
    Floor floor;
    const float grip[]{1,1,1,1},drag[4]{};
    for (float psi:{26.f,34.f}) {
        cage_car::Car car;
        car.init(params(3e7f,1.6f,.5f),glm::mat4(1));
        TrackSetup setup; setup.active=true; setup.psi=psi;
        car.track_setup(setup,0,nullptr);
        PhysicsWorld::WheelFit fit[4]{};
        fit[0].flat=true; fit[0].history.strut=.48f;
        fit[0].history.failures=WheelHistory::burst;
        car.set_surface(grip,drag,fit);
        car.input(0,0,0,1,0);
        run(car,floor,4,1.f/120.f);
        REQUIRE(car.asleep());
        REQUIRE(car.rolling_scale(0)<.74f);
        car.tyre_service();
        REQUIRE_FALSE(car.asleep());
        fit[0].flat=false;
        car.set_surface(grip,drag,fit);
        run(car,floor,4,1.f/120.f);
        REQUIRE(car.asleep());
        car.step(120.f,floor);
        CHECK(car.rolling_scale(0)==1.f);
        CHECK(car.corner(0).strut==.48f);
        CHECK(std::abs(car.corner(0).pressure*30.f-psi)<.01f);
        CHECK(car.corner(0).failures==0);
    }
}

TEST_CASE("Stationary brakes cool and leaking cars age while the solver sleeps", "[cage_car][stint]") {
    Floor floor;
    cage_car::Car a,b;
    const auto p=params(3e7f,1.6f,.5f);
    const float grip[]{1,1,1,1},drag[4]{};
    PhysicsWorld::WheelFit fit[4]{};
    fit[0].history.disc=720;
    fit[0].history.tread=100;
    fit[0].history.failures=WheelHistory::hose;
    for (auto* car:{&a,&b}) {
        car->init(p,glm::translate(glm::mat4(1),{car==&a ? 0.f:8.f,0,0}));
        car->set_surface(grip,drag,fit);
        car->input(0,0,0,1,0);
        run(*car,floor,3,1.f/120.f);
        REQUIRE(car->asleep());
    }
    const auto initial=a.corner(0);
    REQUIRE(initial.brake_factor()<.6f);
    for (int i=0;i<120;++i) {
        a.step_pair(1.f/120.f,floor,b,floor);
        REQUIRE(a.asleep());
        REQUIRE(b.asleep());
    }
    CHECK(a.corner(0).disc<initial.disc);
    CHECK(a.corner(0).fluid<initial.fluid);
    CHECK(a.corner(0).disc==b.corner(0).disc);
    CHECK(a.corner(0).tread<initial.tread);
    run(a,floor,120,1.f/120.f);
    CHECK(a.corner(0).brake_factor()==1.f);
    CHECK(a.corner(0).fluid==0);
    CHECK(a.asleep());
}

TEST_CASE("a disc heats by braking work and recovers in the airflow", "[cage_car]") {
    cage_car::Corner corner;
    corner.brake_heat(.01f,40,2,100,0,.8f,4000);
    CHECK(std::abs(corner.disc-26.f)<.001f);
    for (int i=0;i<100;++i) corner.brake_heat(.1f,40,2,0,0,1,4000);
    CHECK(corner.disc<26.f);
    CHECK(corner.brake_factor()==1.f);
    for (int i=0;i<100;++i) corner.brake_heat(.01f,40,2,150,0,1,4000);
    CHECK(corner.brake_factor()<.9f);
    CHECK(corner.brake_factor()>.5f);
    for (int i=0;i<1200;++i) corner.brake_heat(.1f,40,2,0,0,1,4000);
    CHECK(corner.brake_factor()==1.f);
}

TEST_CASE("a direct arch blow bends one corner and leaves brake drag", "[cage_car]") {
    using cage_car::Corner;
    const float joules=Corner::arch_work({.08f,0,0},.34f,18000);
    CHECK(Corner::arch_work({1.6f,0,0},.34f,18000)==0);
    CHECK(Corner::arch_work({0,1,0},.34f,18000)==0);
    Corner c;
    c.strike({1,0,0},joules,1.f,3800,.34f);
    CHECK(c.bind_torque(3800,.34f)==0.f);
    c.strike({1,0,0},joules,19.f,3800,.34f);
    CHECK(c.tie>.8f);
    CHECK(c.rim>.8f);
    CHECK(c.bind_torque(3800,.34f)>0.f);
}

TEST_CASE("a fresh or relocated car reports all four wheels at its new position before stepping", "[cage_car]") {
    cage_car::Car car;
    const auto p=params(3e7f,1.6f,.5f);
    auto at=glm::translate(glm::mat4(1.f),{617,60,-3576});
    car.init(p,at);
    for (int i=0;i<4;++i)
        CHECK(glm::distance(glm::vec3(at*glm::vec4(p.d.wheel_pos[i],1.f)),glm::vec3(car.wheel(i).xf[3]))<.01f);
    at=glm::rotate(glm::translate(glm::mat4(1.f),{662,60,-3602.5f}),-1.57f,{0,1,0});
    car.teleport(at);
    for (int i=0;i<4;++i)
        CHECK(glm::distance(glm::vec3(at*glm::vec4(p.d.wheel_pos[i],1.f)),glm::vec3(car.wheel(i).xf[3]))<.01f);
}

TEST_CASE("the cage car stands on its four wheels", "[cage_car]") {
    Floor f;
    cage_car::Car car;
    car.init(params(3.0e7f, 1.6f, 0.5f), glm::mat4(1.0f));
    const float strain = run(car, f, 3.0f, 1.0f / 120.0f);
    REQUIRE(car.finite());
    for (int w = 0; w < 4; ++w) CHECK((car.wheel(w).contact || car.asleep()));
    CHECK(glm::length(car.velocity()) < 0.08f);
    CHECK(std::abs(car.pose()[3].y) < 0.12f);              // (stands about where it was built to)
    CHECK(car.rotation()[1].y > 0.995f);                    // level
    CHECK(strain < 0.01f);
}

TEST_CASE("stiff beams and stiff springs stay whole at large steps", "[cage_car]") {
    for (float dt : { 1.0f / 30.0f, 1.0f / 15.0f }) {
        Floor f;
        cage_car::Car car;
        car.init(params(1.0e10f, 3.2f, 0.75f), glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.3f, 0.0f)));
        car.input(0.0f, 0.0f, 0.0f, 1.0f, 0.0f);             // (parked: the handbrake on)
        const float strain = run(car, f, 4.0f, dt);
        REQUIRE(car.finite());
        CHECK(strain < 0.02f);
        CHECK(glm::length(car.velocity()) < 0.1f);
        CHECK(std::abs(car.pose()[3].y) < 0.15f);
    }
}

TEST_CASE("a hard blow: dropped and slammed into the ground at 25 m/s, spinning", "[cage_car]") {
    Floor f;
    cage_car::Car car;
    const glm::mat4 tilt = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 4.0f, 0.0f)), 0.7f, glm::normalize(glm::vec3(1.0f, 0.0f, 0.3f)));
    car.init(params(3.0e7f, 1.6f, 0.5f), tilt);
    car.impulse(glm::vec3(0.0f, -25.0f * 1400.0f, 0.0f), car.com());
    car.angular_impulse(glm::vec3(4000.0f, 2000.0f, 0.0f));
    car.input(0.0f, 0.0f, 0.3f, 1.0f, 0.0f);
    float worst = 0.0f, lowest = 1e9f;
    for (int i = 0; i < 960; ++i) {
        car.step(1.0f / 120.0f, f);
        worst = std::max(worst, car.max_beam_strain());
        for (const glm::vec3& x : car.nodes_world()) lowest = std::min(lowest, x.y);
        REQUIRE(car.finite());
    }
    CHECK(worst < 0.25f);                                   // (squeezed, not torn apart)
    CHECK(lowest > -0.5f);                                  // (it does not go through the floor)
    CHECK(car.com().y < 2.0f);                              // (it came down)
    CHECK(glm::length(car.velocity()) < 1.0f);              // (and lies still at the end)
}

TEST_CASE("the cage car drives forward and turns the way it is steered", "[cage_car]") {
    Floor f;
    cage_car::Car car;
    car.init(params(3.0e7f, 1.6f, 0.5f), glm::mat4(1.0f));
    run(car, f, 1.0f, 1.0f / 120.0f);
    car.input(1.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    run(car, f, 3.0f, 1.0f / 120.0f);
    const glm::vec3 fwd = -car.rotation()[2];
    CHECK(glm::dot(car.velocity(), fwd) > 5.0f);           // forward is -z
    CHECK(car.gear() >= 1);
    car.input(0.4f, 1.0f, 0.0f, 0.0f, 0.4f);
    run(car, f, 1.0f, 1.0f / 120.0f);
    CHECK(car.angular_velocity().y < -0.05f);               // steered right: turning clockwise seen from above
    REQUIRE(car.finite());
    // the brakes stop it
    car.input(0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
    run(car, f, 4.0f, 1.0f / 120.0f);
    CHECK(glm::length(car.velocity()) < 0.5f);
}

TEST_CASE("a cage car left standing goes to sleep and wakes when driven", "[cage_car]") {
    Floor f;
    cage_car::Car car;
    car.init(params(3.0e7f, 1.6f, 0.5f), glm::mat4(1.0f));
    car.input(0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
    run(car, f, 5.0f, 1.0f / 120.0f);
    CHECK(car.asleep());
    car.input(1.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    CHECK(!car.asleep());
}

TEST_CASE("the cage car drives as well 2 km from the origin (floats there hold a tenth of a millimetre)", "[cage_car]") {
    struct FarFloor : Floor {
        void collide(const cage_car::Car& car, std::vector<cage_car::Contact>& out) override { Floor::collide(car, out); }
    } f;
    cage_car::Car car;
    car.init(params(6.0e6f, 1.25f, 0.4f), glm::translate(glm::mat4(1.0f), glm::vec3(1700.0f, 0.0f, 930.0f)));
    run(car, f, 1.0f, 1.0f / 120.0f);
    car.input(0.6f, 0.0f, 0.0f, 0.0f, 0.6f);
    run(car, f, 3.0f, 1.0f / 120.0f);
    CHECK(glm::length(car.velocity()) > 5.0f);
    CHECK(std::abs(car.pose()[3].y) < 0.15f);
}

TEST_CASE("a cage car put deep into the ground comes out of it, it is not fired out", "[cage_car]") {
    Floor f;
    cage_car::Car car;
    car.init(params(3.0e7f, 1.6f, 0.5f), glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.35f, 0.0f)));
    car.input(0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
    float fastest = 0.0f;
    for (int i = 0; i < 360; ++i) { car.step(1.0f / 120.0f, f); fastest = std::max(fastest, glm::length(car.velocity())); }
    REQUIRE(car.finite());
    CHECK(fastest < 8.0f);                                  // (a hard landing's jump, not a launch: 43 m/s before the limits)
    CHECK(car.pose()[3].y > -0.15f);
}

// A SLOPE (2026-12-04, "make cars better handlable on steep slopes. they dont want to go up"): a plane that rises
// toward -z (the way a car faces) at `deg` degrees.
namespace {
struct Slope : cage_car::World {
    glm::vec3 n{ 0.0f, 1.0f, 0.0f };
    explicit Slope(float deg) { const float a = glm::radians(deg); n = glm::vec3(0.0f, std::cos(a), std::sin(a)); }
    void collide(const cage_car::Car& car, std::vector<cage_car::Contact>& out) override {
        for (const glm::vec3& x : car.nodes_world()) {
            const float h = glm::dot(x, n);
            if (h < 0.03f) { cage_car::Contact c; c.p = x; c.q = x - n * h; c.n = n; c.friction = 0.6f; out.push_back(c); }
        }
    }
    bool ray(glm::vec3 from, glm::vec3 dir, float len, float& t, glm::vec3& nn) override {
        const float dn = glm::dot(dir, n), h = glm::dot(from, n);
        if (dn >= -1e-4f || h < 0.0f) return false;
        t = h / -dn; nn = n;
        return t <= len;
    }
};
// metres gained along the slope (uphill +) in `seconds` at full throttle from rest
float climb(float deg, float front_drive, float seconds) {
    Slope f(deg);
    cage_car::Car car;
    cage_car::Params p = params(3.0e7f, 1.6f, 0.5f);
    p.d.front_drive = front_drive;
    const glm::mat4 pose = glm::rotate(glm::mat4(1.0f), glm::radians(deg), glm::vec3(1.0f, 0.0f, 0.0f));
    car.init(p, pose);
    const float dt = 1.0f / 120.0f;
    car.input(0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
    for (float t = 0.0f; t < 1.5f; t += dt) car.step(dt, f);
    const glm::vec3 up_hill(0.0f, std::sin(glm::radians(deg)), -std::cos(glm::radians(deg)));
    const glm::vec3 p0(car.pose()[3]);
    car.input(1.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    for (float t = 0.0f; t < seconds; t += dt) car.step(dt, f);
    REQUIRE(car.finite());
    return glm::dot(glm::vec3(car.pose()[3]) - p0, up_hill);
}
}  // namespace

TEST_CASE("a rear-driven car climbs 23 degrees, a four-wheel-driven one 33; held on the brake it stays", "[cage_car][slope]") {
    // (with the whole 14.2 m/s2 pulling it back - as before 2026-12-04 - the rear-driven one spins its wheels and
    //  slides back down even at 20 degrees: -3.8 m in 4 s, measured with VIBE_OLD_SLOPE=1; no traction control here)
    CHECK(climb(20.0f, 0.0f, 4.0f) > 8.0f);
    CHECK(climb(23.0f, 0.0f, 4.0f) > 3.0f);
    CHECK(climb(33.0f, 0.5f, 4.0f) > 2.5f);
    // the brake holds it on 30 degrees
    Slope f(30.0f);
    cage_car::Car car;
    car.init(params(3.0e7f, 1.6f, 0.5f), glm::rotate(glm::mat4(1.0f), glm::radians(30.0f), glm::vec3(1.0f, 0.0f, 0.0f)));
    car.input(0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
    for (int i = 0; i < 180; ++i) car.step(1.0f / 120.0f, f);
    const glm::vec3 p0(car.pose()[3]);
    for (int i = 0; i < 360; ++i) car.step(1.0f / 120.0f, f);
    CHECK(glm::distance(glm::vec3(car.pose()[3]), p0) < 0.15f);
}

// (2026-12-05 review: at a change up the clutch is out and the drivetrain keeps 1/2 I w^2 - a driven wheel's spin jumps
//  x2.5 - 4 for the change. The traction control read that as wheelspin and cut the throttle to 40 % after every change.)
TEST_CASE("A dry upshift keeps the tyres rolling and the throttle open", "[cage_car][traction][shift]") {
    Floor f;
    cage_car::Car car;
    car.init(params(3.0e7f, 1.6f, 0.5f), glm::mat4(1.0f));
    run(car, f, 1.0f, 1.0f / 120.0f);
    car.input(1.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    const float dt = 1.0f / 120.0f, R = 0.35f;
    float tc_held = 1.0f, tc_raw = 1.0f, low_held = 1.0f, low_raw = 1.0f, slip_shift = 0.0f, slip_else = 0.0f;
    int changes = 0, gear = car.gear(), shifting_steps = 0;
    for (float t = 0.0f; t < 14.0f; t += dt) {
        car.step(dt, f);
        if (car.gear() > gear) ++changes;
        gear = car.gear();
        const glm::vec3 fwd = -car.rotation()[2];
        const float v = glm::dot(car.velocity(), fwd);
        if (v < 4.0f) continue;                                         // (as jeep.cpp: from a standstill the wheels may spin)
        float slip = 0.0f;
        for (int w = 0; w < 4; ++w) if (car.wheel(w).contact) slip = std::max(slip, traction::spin_slip(car.wheel(w).spin, R, v));
        (car.shifting() ? slip_shift : slip_else) = std::max(car.shifting() ? slip_shift : slip_else, slip);
        shifting_steps += car.shifting() ? 1 : 0;
        const float cut = traction::cut_for(slip, 0.22f, 2.2f, 0.40f);
        const float held = traction::through_shift(cut, tc_held, car.shifting(), car.clutch());
        tc_held += (held - tc_held) * std::min(1.0f, dt * (held < tc_held ? 30.0f : 6.0f));
        tc_raw += (cut - tc_raw) * std::min(1.0f, dt * (cut < tc_raw ? 30.0f : 6.0f));
        low_held = std::min(low_held, tc_held); low_raw = std::min(low_raw, tc_raw);
    }
    INFO("changes up " << changes << ", steps in a change " << shifting_steps << ", spin slip in a change " << slip_shift << ", else " << slip_else
         << "; the control's least share: held " << low_held << ", read through the change " << low_raw);
    REQUIRE(changes >= 2);
    REQUIRE(shifting_steps > 0);
    CHECK(slip_else < 0.3f);
    CHECK(slip_shift < .22f); // below the traction control threshold even with no hold
    CHECK(low_held > .95f);
    CHECK(low_raw > .95f);
}

TEST_CASE("Traction control responds to wheelspin as the clutch bites", "[traction][shift]") {
    const float spin=traction::spin_slip(90.f,.35f,18.f);
    const float cut=traction::cut_for(spin,.22f,2.2f,.40f);
    REQUIRE(cut==.4f);
    CHECK(traction::through_shift(cut,.8f,true,0.f)==.8f);
    CHECK(traction::through_shift(1.f,.8f,true,0.f)==.8f);
    CHECK(traction::through_shift(cut,.8f,true,.25f)==cut);
    CHECK(traction::through_shift(cut,.8f,false,1.f)==cut);
}

// THE BODY'S OWN GRIP (2026-12-07; the owner: "when the car jumps and hits the ground, less sliding, more friction, so
// that the nose sticks and the car flips; same sideways with an angle"). The same three throws with the setting
// car_body_grip at 0 (as before: the tyres' grip x the ground's 0.5) and 1 (cage_car.h body_grip_mu): a nose-first
// landing, a side landing at 35 degrees, a slide on the roof. The ground's friction as the game gives it (0.5); the
// body's whole outline touches it (contact_points_world).
namespace {
struct OutlineFloor : cage_car::World {
    void collide(const cage_car::Car& car, std::vector<cage_car::Contact>& out) override {
        for (const glm::vec3& x : car.contact_points_world())
            if (x.y < 0.03f) { cage_car::Contact c; c.p = x; c.q = glm::vec3(x.x, 0.0f, x.z); c.n = glm::vec3(0, 1, 0); c.friction = 0.5f; c.depth = -x.y; out.push_back(c); }
    }
    bool ray(glm::vec3 from, glm::vec3 dir, float len, float& t, glm::vec3& n) override {
        if (dir.y >= -1e-4f || from.y < 0.0f) return false;
        t = from.y / -dir.y; n = glm::vec3(0, 1, 0);
        return t <= len;
    }
};
struct Throw {
    float slid = 0.0f;          // m: how far the centre of mass went along the ground from the first touch of the body
    float turned = 0.0f;        // deg: the most the car's up turned from straight up after that touch
    bool  over = false;         // it went past its side (up pointing down at some time) - flipped / rolled
    float rest_s = -1.0f;       // s after the touch it was at rest (under 0.3 m/s), -1 never
    float rise = 0.0f;          // m: the most the centre of mass rose over where it was at the touch (no launch)
    int   watchdog = 0;
    bool  finite = true;
};
// `pose` where it starts, `v` its speed; for 8 s
Throw throw_car(float grip_setting, const glm::mat4& pose, glm::vec3 v) {
    cage_car::set_body_grip(grip_setting);
    OutlineFloor f;
    cage_car::Car car;
    car.init(params(3.0e7f, 1.6f, 0.5f), pose);
    car.impulse(v * 1400.0f, car.com());
    Throw r;
    bool touched = false;
    glm::vec3 c0(0.0f);
    const float up0 = car.rotation()[1].y;
    for (int i = 0; i < 960; ++i) {
        car.step(1.0f / 120.0f, f);
        r.finite = r.finite && car.finite();
        const glm::vec3 c = car.com();
        if (!touched && car.body_contacts() > 0) { touched = true; c0 = c; }
        if (!touched) continue;
        const float up = car.rotation()[1].y;
        r.turned = std::max(r.turned, glm::degrees(std::acos(std::clamp(up, -1.0f, 1.0f))));
        if (up < -0.05f && up0 > 0.0f) r.over = true;
        if (up > 0.05f && up0 < 0.0f) r.over = true;
        r.rise = std::max(r.rise, c.y - c0.y);
        if (r.rest_s < 0.0f && glm::length(car.velocity()) < 0.3f) r.rest_s = float(i) / 120.0f;
        r.slid = glm::length(glm::vec2(c.x - c0.x, c.z - c0.z));
    }
    r.watchdog = car.watchdog();
    cage_car::set_body_grip(1.0f);
    return r;
}
void print_throw(const char* what, float s, const Throw& r) {
    std::printf("[body_grip] %-34s car_body_grip %.1f | slid %5.2f m  turned %5.1f deg  over %s  at rest %5.2f s  rose %4.2f m  watchdog %d\n",
                what, double(s), double(r.slid), double(r.turned), r.over ? "YES" : "no ", double(r.rest_s), double(r.rise), r.watchdog);
}
// nose first: 55 degrees nose down, 2.8 m up, 14 m/s forward (-z) and 4 m/s down (at 40 degrees the front wheels land with the nose)
glm::mat4 nose_pose() { return glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 2.8f, 0.0f)), glm::radians(-55.0f), glm::vec3(1, 0, 0)); }
const glm::vec3 kNoseV(0.0f, -4.0f, -14.0f);
// on its side: rolled 60 degrees (the -x side low; under ~50 its wheels land first and the tyres take it), 2.2 m up,
// 12 m/s toward -x and 4 m/s down
glm::mat4 side_pose() { return glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 2.2f, 0.0f)), glm::radians(60.0f), glm::vec3(0, 0, 1)); }
const glm::vec3 kSideV(-12.0f, -4.0f, 0.0f);
// on its roof: upside down just over the ground, 12 m/s forward
glm::mat4 roof_pose() { return glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.65f, 0.0f)), glm::radians(180.0f), glm::vec3(0, 0, 1)); }
const glm::vec3 kRoofV(0.0f, 0.0f, -12.0f);
}  // namespace

TEST_CASE("Glancing off the floor between the wheels bleeds speed without pitching the car over", "[car_landing][body_grip]") {
    // A raised strip between the wheel tracks supports the shell only.
    struct Strip : OutlineFloor {
        bool ray(glm::vec3,glm::vec3,float,float&,glm::vec3&) override { return false; }
    } strip;
    for (float sign:{-1.f,1.f}) {
        cage_car::Car car;
        const auto p=params(3.e7f,1.6f,.5f);
        car.init(p,glm::mat4(1.f));
        car.impulse(glm::vec3(0,-5,sign*30.f)*p.d.mass,car.com());
        int contacts=0;
        float min_up=1.f;
        for (int i=0;i<36;++i) {
            car.step(1.f/120.f,strip);
            contacts+=car.body_contacts();
            min_up=std::min(min_up,car.rotation()[1].y);
        }
        const auto v=car.velocity();
        CAPTURE(sign,v.z,v.y,min_up);
        CHECK(contacts>0);
        CHECK(car.finite());
        CHECK(car.watchdog()==0);
        CHECK(min_up>.97f);
        CHECK(std::abs(v.y)<1.f);
        CHECK(sign*v.z>24.f);
        CHECK(sign*v.z<29.5f);
        std::printf("[underbody] floor at 30 m/s, %.2f m/s remaining, up %.4f\n",sign*v.z,min_up);
    }
}

TEST_CASE("the body's own grip: a nose that lands catches and the car goes over it", "[cage_car][body_grip]") {
    const Throw a = throw_car(0.0f, nose_pose(), kNoseV), b = throw_car(1.0f, nose_pose(), kNoseV);
    print_throw("nose first 55 deg, 14 m/s", 0.0f, a); print_throw("nose first 55 deg, 14 m/s", 1.0f, b);
    REQUIRE(a.finite); REQUIRE(b.finite);
    // (2026-12-07: before, it slid 42 m on its nose and fell back onto its wheels; now over its nose in 4.4 m, at rest in 1.3 s)
    CHECK(!a.over);
    CHECK(b.over);                              // (it is levered over its nose, not slid along on it)
    CHECK(b.slid < 0.5f * a.slid);
    CHECK(b.rise < 1.2f);                       // (no launch: what it rises is what it turns over its nose)
    CHECK(b.rest_s > 0.0f);
    CHECK(b.watchdog <= a.watchdog + 2);
}

TEST_CASE("the body's own grip: landing on its side at 60 degrees it rolls", "[cage_car][body_grip]") {
    const Throw a = throw_car(0.0f, side_pose(), kSideV), b = throw_car(1.0f, side_pose(), kSideV);
    print_throw("side 60 deg, 12 m/s", 0.0f, a); print_throw("side 60 deg, 12 m/s", 1.0f, b);
    REQUIRE(a.finite); REQUIRE(b.finite);
    CHECK(!a.over);                             // (before: it slid on its sill and fell back onto its wheels)
    CHECK(b.over);                              // (now the sill catches and it rolls over it)
    CHECK(b.slid < a.slid);
    CHECK(b.rise < 1.5f);
}

TEST_CASE("the body's own grip: on its roof it slides and comes to rest, not stuck at once", "[cage_car][body_grip]") {
    const Throw a = throw_car(0.0f, roof_pose(), kRoofV), b = throw_car(1.0f, roof_pose(), kRoofV);
    print_throw("roof slide, 12 m/s", 0.0f, a); print_throw("roof slide, 12 m/s", 1.0f, b);
    REQUIRE(a.finite); REQUIRE(b.finite);
    CHECK(b.rest_s > 0.0f);
    CHECK(b.slid > 4.0f);                       // (a flat roof slides: 0.7 of the surface's grip)
    CHECK(b.slid < a.slid * 1.05f);
    CHECK(b.watchdog <= a.watchdog + 2);
}

TEST_CASE("the body's own grip: the rule's numbers", "[cage_car][body_grip]") {
    CHECK(std::abs(cage_car::body_grip_mu(1.0f, 0.0f, 0.0f, 0.5f, 1.0f) - 0.9f) < 1e-4f);      // road, an edge
    CHECK(std::abs(cage_car::body_grip_mu(1.0f, 1.0f, 0.0f, 0.5f, 1.0f) - 0.63f) < 1e-4f);     // road, a flat panel
    CHECK(cage_car::body_grip_mu(0.8f, 0.0f, 0.0f, 0.4f, 1.0f) < 0.9f);                         // grass less
    CHECK(std::abs(cage_car::body_grip_mu(1.0f, 0.0f, 1.0f, 0.5f, 1.0f) - 1.9f) < 1e-4f);      // dug in
    CHECK(std::abs(cage_car::body_grip_mu(1.0f, 0.0f, 1.0f, 0.5f, 0.0f) - 0.5f) < 1e-4f);      // setting 0: as before
}
