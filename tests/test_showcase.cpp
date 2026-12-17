#include <catch2/catch_test_macros.hpp>
#include "game/showcase_camera.h"
#include <set>

namespace sc = vibe::showcase;

TEST_CASE("Demo mode lists unique playable reels with finite camera rails", "[showcase]") {
    std::set<sc::Reel> ids;
    REQUIRE(sc::find("unknown") == sc::Off);
    for (auto& choice : sc::menu) {
        REQUIRE(ids.insert(choice.id).second);
        REQUIRE(sc::find(choice.key) == choice.id);
        sc::active = choice.id;
        REQUIRE(sc::runtime() > 0);
        REQUIRE(sc::runtime(choice.id) == sc::runtime());
        if (sc::active == sc::Island || sc::active == sc::Rooms || sc::active == sc::Descent || sc::active == sc::Launch) {
            for (float t = 0; t < sc::runtime(); t += .25f) {
                const auto frame = sc::camera(t);
                const auto distance = glm::distance(frame.eye,frame.look);
                REQUIRE(std::isfinite(distance));
                REQUIRE(distance > .5f);
            }
        }
    }
    REQUIRE(ids.size() == 8);
    sc::active = sc::Off;
}

TEST_CASE("Road movie changes cars and delivers at least fifty moving shots", "[showcase]") {
    std::set<int> cars;
    std::set<std::string_view> routes;
    sc::active = sc::Drive;
    REQUIRE(sc::driveShots >= 50);
    for (int i=0; i<sc::driveShots; ++i) {
        sc::elapsed = i * sc::shotSeconds;
        REQUIRE(sc::shot() == i);
        REQUIRE(sc::leg() == i/sc::shotsPerLeg);
        cars.insert(sc::drives[sc::leg()].car);
        routes.insert(sc::drives[sc::leg()].route);
        const auto start = sc::angle();
        sc::elapsed += .9f*sc::shotSeconds;
        REQUIRE(sc::angle().yaw != start.yaw);
        REQUIRE(sc::angle().radius >= 4);
    }
    REQUIRE(cars.size() == std::size(sc::drives));
    REQUIRE(routes.size() == std::size(sc::drives));
    sc::elapsed = sc::runtime();
    REQUIRE(sc::leg() == int(std::size(sc::drives))-1);
    sc::active = sc::Off;
    sc::elapsed = 0;
}
