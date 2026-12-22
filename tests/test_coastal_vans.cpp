#include "engine/cage_car.h"
#include "engine/car_damage.h"
#include "engine/car_plate.h"
#include "engine/coastal_vans.h"
#include "engine/electric_motor.h"
#include "game/level.h"
#include "npc/car_handling.h"
#include "npc/car_kinds.h"

#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using namespace vibe;

TEST_CASE("One Bries and one Storm occupy distinct bays clear of commuters", "[coastal_vans][car]") {
    const auto& vans = coastal_vans::cars;
    REQUIRE(vans.size() == 2);
    CHECK(std::string_view(vans[0].dir) == "assets/bries");
    CHECK(std::string_view(vans[1].dir) == "assets/storm");
    CHECK(vans[0].trail != vans[1].trail);
    const glm::vec3 tower{1768.f,66.f,4096.f};
    for (const auto& van : vans) {
        const auto spot = coastal_vans::parking(tower,van);
        CHECK(spot.x + 2.7f < tower.x + 16.f - 2.7f);
        CHECK(spot.y < tower.z - 5.f);
        CHECK(spot.y > tower.z - 17.25f + 3.f);
        CHECK(std::sin(spot.z) > .99f);
        for (const auto& kind : npc::kCarKind)
            CHECK(std::string(van.dir) != std::string("assets/")+kind.dir);
    }
    CHECK(std::abs(vans[0].north-vans[1].north) >= 5.f);
}

namespace {
struct Pavement final : cage_car::World {
    void collide(const cage_car::Car&, std::vector<cage_car::Contact>&) override {}
    bool ray(glm::vec3 from, glm::vec3 dir, float len, float& t, glm::vec3& n) override {
        if (dir.y >= 0 || from.y < 0) return false;
        n = {0,1,0};
        t = -from.y/dir.y;
        return t <= len;
    }
};

// The rigid vehicle uses Jolt's automatic transmission. Check that it holds
// the fixed reduction when the pedal is released, including in reverse.
void check_rigid_drive(PhysicsWorld::VehicleDesc d) {
    PhysicsWorld world;
    const PhysicsWorld::StaticBox ground{{0.f,-.5f,0.f},{100.f,.5f,100.f}};
    world.add_static_boxes(&ground,1);
    d.position = {0,.12f,0};
    REQUIRE(world.vehicle_create(d));
    REQUIRE_FALSE(world.vehicle_is_cage());
    PhysicsWorld::VehicleState s;
    auto run = [&](float drive, float brake, int ticks) {
        for (int step=0; step<ticks; ++step) {
            world.vehicle_input(drive,0,brake,0,1.f/60.f);
            world.step(1.f/60.f);
        }
        REQUIRE(world.vehicle_state(s));
        CHECK(s.body[1].y > .97f);
    };
    run(0,0,100);
    for (bool contact : s.wheel_contact) CHECK(contact);
    CHECK(s.rpm < 1.f);
    for (int direction : {1,-1}) {
        CAPTURE(direction);
        run(.85f*direction,0,180);
        const float speed = -direction*s.velocity.z;
        REQUIRE(speed > 6.f);
        run(0,0,60);
        CHECK(s.gear == direction);
        CHECK(s.rpm > 900.f);
        CHECK(-direction*s.velocity.z < speed-.35f);
        run(0,1,180);
        CHECK(std::abs(s.velocity.z) < .3f);
    }
}
}

TEST_CASE("Tower EV meshes fit their tyres and drive on both vehicle solvers", "[coastal_vans][car]") {
    for (const auto& van : coastal_vans::cars) {
        const std::string dir = van.dir;
        const auto leaf = dir.substr(dir.find_last_of('/')+1);
        CAPTURE(dir);
        std::ifstream config(dir+"/car.json");
        REQUIRE(config.good());
        std::ostringstream data;
        data << config.rdbuf();
        const auto json = data.str();
        auto value = [&](const char* name, size_t start = 0) {
            const size_t key = json.find(std::string("\"")+name+"\"",start);
            REQUIRE(key != std::string::npos);
            const size_t colon = json.find(':',key);
            REQUIRE(colon != std::string::npos);
            return json.c_str()+colon+1;
        };
        cage_car::Params p;
        auto& d = p.d;
        REQUIRE_FALSE(d.electric);
        coastal_vans::tune(d,van.trail);
        REQUIRE(d.electric);
        REQUIRE(d.gears.size() == 1);
        CHECK(d.engine_idle_rpm == 0.f);
        REQUIRE(std::sscanf(value("wheel_radius"),"%f",&d.wheel_radius) == 1);
        REQUIRE(std::sscanf(value("wheel_width"),"%f",&d.wheel_width) == 1);
        int i = 0;
        for (auto key : {"front_left","front_right","rear_left","rear_right"}) {
            auto& w = d.wheel_pos[i];
            REQUIRE(std::sscanf(value(key)," [ %f , %f , %f",&w.x,&w.y,&w.z) == 3);
            CHECK((w.x < 0) == (i%2 == 0));
            CHECK((w.z < 0) == (i < 2));
            CHECK(w.y == d.wheel_radius);
            ++i;
        }
        size_t at = json.find("\"collision_boxes\"");
        while ((at = json.find("\"center\"",at)) != std::string::npos) {
            PhysicsWorld::StaticBox box;
            auto& c = box.center;
            auto& h = box.half_extents;
            REQUIRE(std::sscanf(value("center",at)," [ %f , %f , %f",&c.x,&c.y,&c.z) == 3);
            REQUIRE(std::sscanf(value("half_extents",at)," [ %f , %f , %f",&h.x,&h.y,&h.z) == 3);
            REQUIRE(glm::all(glm::greaterThan(h,glm::vec3(0.f))));
            d.boxes.push_back(box);
            ++at;
        }
        REQUIRE_FALSE(d.boxes.empty());

        size_t triangles = 0;
        glm::vec3 lo(10.f), hi(-10.f);
        std::vector<glm::vec3> body;
        bool rim = false, paint = false, glass = false, head = false, brake = false, reverse = false;
        float radius = 0;
        for (std::string part : {"body","wheel","steering"}) {
            const auto groups = game::load_mesh_groups((dir+"/"+part+".mesh").c_str());
            REQUIRE_FALSE(groups.empty());
            CHECK(groups.size() <= (part=="body" ? 17 : 5));
            for (const auto& g : groups) {
                REQUIRE_FALSE(g.mesh.idx.empty());
                triangles += (part=="wheel" ? 4 : 1)*g.mesh.idx.size()/3;
                if (part=="body") {
                    paint |= g.name=="s_paint";
                    glass |= g.name=="s_glass";
                    head |= g.name=="s_light";
                    brake |= g.name=="s_light_brake";
                    reverse |= g.name=="s_light_rev";
                    for (const auto& v : g.mesh.verts) {
                        body.push_back(v.p);
                        lo = glm::min(lo,v.p);
                        hi = glm::max(hi,v.p);
                    }
                } else if (part=="wheel") {
                    for (const auto& v : g.mesh.verts) {
                        if (g.name=="s_tyre") radius = std::max(radius,std::hypot(v.p.y,v.p.z));
                        if (g.name=="s_rim" && v.p.x > .25f*d.wheel_width) rim = true;
                    }
                }
            }
        }
        CHECK(triangles < 36000);
        CHECK(rim);
        CHECK(paint);
        CHECK(glass);
        CHECK(head);
        CHECK(brake);
        CHECK(reverse);
        CHECK(std::abs(radius-d.wheel_radius) < .01f);
        REQUIRE_FALSE(body.empty());
        const auto plates = car_plate::mounts(dir);
        CHECK(std::abs(plates.front.z-lo.z) < .2f);
        CHECK(std::abs(plates.rear.z-hi.z) < .2f);
        const auto* hd = npc::car_handling(leaf.c_str());
        REQUIRE(hd);
        REQUIRE(hd->on);
        REQUIRE(npc::car_entry_kind(leaf.c_str()));
        d.structure = car_structure::layout(dir);
        REQUIRE(d.structure.model == leaf);
        d.gravity = 14.2f;
        d.suspension_travel_up = hd->travel_up*d.wheel_radius;
        d.suspension_travel_down = hd->travel_down*d.wheel_radius;
        d.long_travel = hd->long_travel;
        d.bump_stop = 1.f;
        check_rigid_drive(d);
        p.chassis_k = hd->chassis_k;
        p.chassis_damp = hd->chassis_damp;
        const auto cage = car_damage::build_cage(body.data(),body.size(),lo,hi);
        REQUIRE(cage.rest.size() >= 8);
        p.nodes = cage.rest;
        for (const auto& b : cage.beams) p.beams.push_back({b.a,b.b});
        Pavement road;
        cage_car::Car car;
        car.init(p,glm::mat4(1.f));
        auto run = [&](float drive, float brake, int ticks) {
            car.input(drive,0,brake,0,std::abs(drive));
            for (int step=0; step<ticks; ++step) car.step(1.f/120.f,road);
            CHECK(car.rotation()[1].y > .97f);
        };
        run(0,0,120);
        for (int w=0; w<4; ++w) CHECK(car.wheel(w).contact);
        run(.85f,0,360);
        const float speed = -car.velocity().z;
        CHECK(speed > 6.f);
        CHECK(car.gear() == 1);
        CHECK(car.rpm() > 900.f);
        run(0,0,120);
        CHECK(-car.velocity().z < speed-.35f);
        run(0,1,360);
        CHECK(std::abs(car.velocity().z) < .3f);
        run(-.6f,0,180);
        CHECK(car.gear() < 0);
        CHECK(car.velocity().z > 1.f);
    }
}

TEST_CASE("Electric drive and sound follow torque, lift-off and reverse", "[coastal_vans][car]") {
    CHECK(electric_drive::torque(0.f)==1.f);
    CHECK(electric_drive::torque(.5f)>electric_drive::torque(.9f));
    CHECK(electric_drive::torque(1.f)==0.f);
    CHECK(electric_drive::regen(0,0)==0.f);
    CHECK(electric_drive::regen(0,2500)>0.f);
    CHECK(electric_drive::regen(1,2500)==0.f);
    auto render = [](bool trail, bool reverse, float rpm) {
        electric_motor::Voice voice(trail);
        voice.drive(rpm,.75f,reverse);
        std::vector<float> out(12000);
        REQUIRE(voice.read(out.data(),out.size()) == out.size());
        float peak = 0;
        REQUIRE(std::all_of(out.begin(),out.end(),[](float v){ return std::isfinite(v); }));
        for (float v : out) peak = std::max(peak,std::abs(v));
        CHECK(peak < 1.f);
        if (rpm == 0) CHECK(peak == 0.f);
        else CHECK(peak > .1f);
        return out;
    };
    render(false,false,0);
    const auto bries = render(false,false,900);
    CHECK(bries != render(true,false,900));
    CHECK(bries != render(false,true,900));
    CHECK(bries != render(false,false,9000));
}
