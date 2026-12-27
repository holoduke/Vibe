// A parked car that drives off keeps its model (npc/car_pool.h): the walker's car is the car that leaves.
#include <catch2/catch_test_macros.hpp>

#include "npc/car_pool.h"
#include "npc/regional.h"

#include <cmath>
#include <string>
#include <vector>

using namespace vibe::npc;

namespace {
struct E { std::string dir; int agent = -1; bool still = false; int dents = 0; };
auto kind = [](const E& e) { return e.dir; };
int count_still(const std::vector<E>& p) { int n = 0; for (const E& e : p) n += e.still ? 1 : 0; return n; }
}  // namespace

TEST_CASE("Route buses enter collision traffic with their own model even at a stop", "[carpool][bus]") {
    Road road;
    road.length=3000;
    constexpr float radius=3000.f/6.2831853f;
    road.at=[](float s,glm::vec3& pos,glm::vec2& dir) {
        const float a=s/radius;
        pos={radius*std::sin(a),0,-radius*std::cos(a)};
        dir={std::cos(a),std::sin(a)};
        return true;
    };
    World world;
    world.set_road(road);
    world.set_bus({{0,0,-radius},{0,0,radius}},{{0,0,-radius-30},{0,0,radius+30}},3);
    world.populate(11);
    world.update(kStep);
    auto views=world.state();
    std::vector<int> buses;
    for (size_t i=0;i<views.size();++i)
        if (views[i].kind==Kind::Car && (views[i].style&kCarBus)) buses.push_back(int(i));
    REQUIRE(buses.size()==6);
    auto count=0;
    for (const auto& entry:car_pool::requests(views,glm::vec3(0),700,true)) {
        if (entry.shuttle_slot<0) continue;
        REQUIRE(entry.shuttle_slot<6);
        CHECK(entry.agent==buses[entry.shuttle_slot]);
        ++count;
    }
    CHECK(count==6);
    views[buses[0]].hidden=true;
    views[buses[1]].pos={1000,0,0};
    auto& stopped=views[buses[3]];
    stopped.pos={0,0,0};
    stopped.speed=0;
    stopped.style|=kCarBusDoors;
    const auto near=car_pool::requests(views,glm::vec3(0),10,true);
    REQUIRE_FALSE(near.empty());
    CHECK(near.front().agent==buses[3]);
    CHECK(near.front().shuttle_slot==3);
    for (const auto& entry:car_pool::requests(views,glm::vec3(0),700,false)) {
        CHECK(entry.shuttle_slot<0);
        CHECK((views[entry.agent].style&kCarBus)==0);
    }
}

TEST_CASE("Airport service cannot move a struck shuttle back into the car", "[carpool][bus]") {
    World world;
    REQUIRE(world.load_site(std::string(VIBE_SOURCE_DIR)+"/levels/city/places/service_station/gasstation.nav",glm::vec3(0)));
    REQUIRE(world.add_site(std::string(VIBE_SOURCE_DIR)+"/levels/city/places/airfield/airfield.nav",glm::vec3(1300,66,-500)));
    world.populate(9,0);
    Regional service;
    const auto start=service.shuttle();
    world.set_eyes({start});
    auto tick=[&] { world.set_regional(service); world.update(kStep); };
    tick();
    int agent=-1;
    for (const auto& entry:car_pool::requests(world.state(),start,10,true))
        if (entry.shuttle_slot>=0) agent=entry.agent;
    REQUIRE(agent>=0);
    REQUIRE(world.push_car(agent,{5,0,0},.2f,true));
    for (int i=0;i<80;++i) tick();
    const auto displaced=world.state()[agent].pos;
    CHECK(displaced.x>start.x+.25f);
    CHECK(world.state()[agent].speed==0);
    world.set_eyes({});
    for (int i=0;i<100;++i) tick();
    CHECK(glm::distance(world.state()[agent].pos,start)<.01f);
}

TEST_CASE("a reserved shuttle cannot be reassigned to the parked pool", "[carpool]") {
    std::vector<E> pool = { { "bus" }, { "saloon", 5, true } };
    const int other=car_pool::hand_over_to_moving(pool,1,kind,[](const E& e) { return e.dir!="bus"; });
    CHECK(other==-1);
    CHECK_FALSE(pool[0].still);
}

TEST_CASE("a parked car keeps its model, kind and dents when it drives off", "[carpool]") {
    std::vector<E> pool = { { "saloon", -1, false }, { "suv", 7, false }, { "suv", 3, true, 2 }, { "saloon", -1, true } };
    const int before = count_still(pool);
    const int other = car_pool::hand_over_to_moving(pool, 2, kind);
    CHECK(pool[2].agent == 3);          // the same model is still the commuter's car
    CHECK(pool[2].dir == "suv");
    CHECK(pool[2].dents == 2);
    CHECK_FALSE(pool[2].still);         // ... now of the moving pool
    CHECK(other == 0);                  // a free moving model went to the standing pool
    CHECK(pool[0].still);
    CHECK(count_still(pool) == before); // the pools keep their sizes
}

TEST_CASE("a free model of the same kind is preferred for the standing pool", "[carpool]") {
    std::vector<E> pool = { { "saloon", -1, false }, { "suv", -1, false }, { "suv", 3, true } };
    CHECK(car_pool::hand_over_to_moving(pool, 2, kind) == 1);
}

TEST_CASE("with no free moving model the car still keeps its model", "[carpool]") {
    std::vector<E> pool = { { "saloon", 1, false }, { "suv", 3, true } };
    CHECK(car_pool::hand_over_to_moving(pool, 1, kind) == -1);
    CHECK(pool[1].agent == 3);
    CHECK_FALSE(pool[1].still);
    CHECK(car_pool::hand_over_to_moving(pool, 0, kind) == -1);      // (one of the moving pool: nothing to hand over)
}
