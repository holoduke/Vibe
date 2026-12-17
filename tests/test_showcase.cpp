#include <catch2/catch_test_macros.hpp>
#include "game/showcase_camera.h"
#include "game/showcase_drive.h"
#include <set>

namespace sc = vibe::showcase;

TEST_CASE("Film cuts reset on the boundary and cars brake for bends", "[showcase]") {
    for (auto [film,seconds] : {std::pair{sc::Drive,4.f},std::pair{sc::Rooms,5.f},
                                std::pair{sc::Island,7.f},std::pair{sc::Launch,7.f},std::pair{sc::Flight,6.f}}) {
        CHECK(sc::cameraIndex(film,seconds-.001f)==0);
        CHECK(sc::cameraIndex(film,seconds)==1);
        CHECK(sc::cameraIndex(film,seconds+.001f)==1);
    }
    const auto& sports=sc::drives[6];
    std::vector<glm::vec4> route;
    for (int i=0;i<320;++i) route.emplace_back(float(i)*3,0,0,44);
    for (int i=1;i<80;++i) route.emplace_back(957,0,float(i)*3,44);
    sc::planDrive(route,sports);
    CHECK(route[0].w>40.f);
    CHECK(sports.entrySpeed>28.f);
    CHECK(route[319].w<9.f);
    CHECK(route[310].w<20.f);
    CHECK(route.back().w==0.f);
}

TEST_CASE("Road movie follows wheel height and speed across cuts at different frame rates", "[showcase]") {
    sc::RoadMovie movie;
    REQUIRE_FALSE(movie.start(1,{},sc::drives[1]));
    std::vector<glm::vec4> route;
    for (int i=0;i<350;++i) {
        route.emplace_back(i*3.f,10.f+.15f*i,850.f,44.f);
        if (i%10==0) route.push_back(route.back());
    }
    for (int fps : {30,60,144}) {
        REQUIRE(movie.start(6,route,sc::drives[6]));
        for (int i=0; i<20*fps; ++i) {
            const auto pose=movie.advance(1.f/fps);
            REQUIRE(std::abs(pose.position.y-10.f-pose.position.x*.05f)<.001f);
            REQUIRE(std::abs(pose.position.z-850.f)<.001f);
            REQUIRE(glm::length(pose.velocity)>31.f);
            REQUIRE(glm::length(pose.velocity)<44.01f);
        }
        CHECK(movie.distance>850.f);
        CHECK(movie.distance<865.f);
        CHECK(movie.slide==0.f);
    }
    route.clear();
    for (int i=0;i<300;++i) route.emplace_back(45.f*std::sin(i*.05f),1.f,45.f*std::cos(i*.05f),29.f);
    REQUIRE(movie.start(8,route,sc::drives[8]));
    CHECK(movie.distance==0.f);
    for (int i=0;i<150;++i) movie.advance(1.f/60.f);
    CHECK(std::abs(movie.slide)>.20f);
    CHECK(std::abs(movie.slide)<=.34f);
    CHECK(movie.steer*movie.slide<0.f);
    CHECK(movie.rearTravel>movie.distance);
    REQUIRE(movie.start(6,route,sc::drives[6]));
    CHECK(movie.slide==0.f);
    CHECK(movie.rearTravel==0.f);
}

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
