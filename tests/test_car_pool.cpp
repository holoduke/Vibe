// A parked car that drives off keeps its model (npc/car_pool.h): the walker's car is the car that leaves.
#include <catch2/catch_test_macros.hpp>

#include "npc/car_pool.h"

#include <string>
#include <vector>

using namespace vibe::npc;

namespace {
struct E { std::string dir; int agent = -1; bool still = false; int dents = 0; };
auto kind = [](const E& e) { return e.dir; };
int count_still(const std::vector<E>& p) { int n = 0; for (const E& e : p) n += e.still ? 1 : 0; return n; }
}  // namespace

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
