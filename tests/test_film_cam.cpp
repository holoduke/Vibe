// THE FILM CAMERA (engine/film_cam.h): shots read from text, moves without a jump, a walker who follows his line.
#include "engine/film_cam.h"

#include <catch2/catch_test_macros.hpp>

namespace film = vibe::film;

TEST_CASE("film: shots are read, a broken one is left out", "[film]") {
    int bad = -1;
    const auto s = film::parse("100:4:we0.2s3:0,1,0,0,1,-5,60/4,2,0,0,1,-5;220:2:p:1,2,-3,0,1,4;broken;9:1:x:1,2,3,4,5,6;9:1:w:1,2,3", &bad);
    REQUIRE(s.size() == 2);
    CHECK(bad == 3);
    CHECK(s[0].keys.size() == 2);
    CHECK(s[0].keys[1].fov == 60.0f);      // (the lens stays when a key leaves it out)
    CHECK(s[0].ease == 0.2f);
    CHECK(std::abs(s[0].sway - 0.03f) < 1e-6f);
    CHECK(s[1].mode == 'p');
    CHECK(film::shot_at(s, 0.0f) == 0);
    CHECK(film::shot_at(s, 219.0f) == 0);
    CHECK(film::shot_at(s, 220.0f) == 1);
    CHECK(film::parse(nullptr).empty());
}

TEST_CASE("film: a move goes through its ends, evenly and without a jump", "[film]") {
    const auto s = film::parse("60:5:we0:0,10,0,0,0,-20,70/10,12,-4,0,0,-20/60,30,-10,20,0,-40,40/64,30,-14,20,0,-44");
    REQUIRE(s.size() == 1);
    CHECK(glm::distance(film::sample(s[0], 0.0f).eye, s[0].keys.front().eye) < 1e-3f);
    CHECK(glm::distance(film::sample(s[0], 60.0f + 300.0f).eye, s[0].keys.back().eye) < 1e-3f);
    glm::vec3 before = film::sample(s[0], 60.0f).eye, step{ 0.0f };
    float most = 0.0f, turn = 0.0f;
    for (int f = 61; f <= 360; ++f) {
        const auto k = film::sample(s[0], float(f));
        const glm::vec3 d = k.eye - before;
        most = std::max(most, glm::length(d));
        if (f > 61) turn = std::max(turn, glm::distance(d, step));
        step = d; before = k.eye;
        CHECK(k.fov > 35.0f); CHECK(k.fov < 75.0f);
    }
    CHECK(most < 0.6f);        // (66 m in 300 frames: 0.22 a frame on average)
    CHECK(turn < 0.05f);       // (a corner or a jump at a key would be the speed itself, 0.2 and more)
}

TEST_CASE("film: a walker follows his line to its end", "[film]") {
    auto w = film::parse_walk("120:walk:0,-10/10,-20/30,-20");
    REQUIRE(w.to.size() == 3);
    CHECK(w.from == 120);
    glm::vec2 p(0.0f);
    float yaw = 0.0f; int steps = 0;
    while (film::steer(w, p, yaw) && steps < 5000) { p += 0.03f * glm::vec2(std::sin(yaw), -std::cos(yaw)); ++steps; }
    CHECK(steps < 1700);
    CHECK(glm::distance(p, glm::vec2(30.0f, -20.0f)) < 0.7f);
    CHECK(film::parse_walk("5:run:1,2").run);
}
