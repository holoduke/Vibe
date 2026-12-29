// THE FILM CAMERA (engine/film_cam.h): shots read from text, moves without a jump, a walker who follows his line.
#include "engine/film_cam.h"
#include "engine/film_path.h"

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

TEST_CASE("film: a planned move is read a row a frame, and goes with the car as firmly as it says", "[film]") {
    std::istringstream in("# made by moves.py\n100 0 5 0 0 0 -10 60 0 0 1 0 0\n101 1 5 0 1 0 -10 58 3 0.5 2 0 0\n102 2 5 0 2 0 -10 56 6 1 3 0 0\n104 9 9 9 9 9 9 50 0 1 0 0 0\n");
    int bad = -1;
    const film::Path p = film::read_path(in, &bad);
    CHECK(p.first == 100); CHECK(p.rows.size() == 3); CHECK(bad == 5);      // (frame 103 is missing)
    const glm::vec3 car(4.0f, 0.0f, 0.0f), far_off(900.0f, 0.0f, 0.0f);
    CHECK(film::path_at(p, 7, nullptr).eye.x == 0.0f);
    CHECK(film::path_at(p, 500, nullptr).fov == 56.0f);
    CHECK(film::path_at(p, 100, &car).eye.x == 0.0f);                       // (not held: the car's own way does not matter)
    CHECK(film::path_at(p, 101, &car).eye.x == 2.0f);                       // (half of the 2 m it lies off)
    CHECK(film::path_at(p, 102, &car).look.x == 3.0f);
    CHECK(film::path_at(p, 102, &far_off).eye.x == 2.0f);                   // (another race than the one written down: left alone)
}

TEST_CASE("film path: the sun and the clock of a flight, and its parts of a picture", "[film]") {
    std::istringstream in("# parts 8\n# own\n600 0 10 0 0 10 -5 70 0 0 0 0 0 14.5 50\n601 0 11 0 0 11 -5 70 0 0 0 0 0 14.6 50.1\n");
    int bad = 0; const film::Path p = film::read_path(in, &bad);
    REQUIRE(bad == 0); REQUIRE(p.rows.size() == 2); CHECK(p.parts == 8); CHECK(p.own); CHECK_FALSE(p.then_own);
    CHECK_FALSE(film::has(p, 599)); CHECK(film::has(p, 600)); CHECK(film::has(p, 900));      // (the last row holds on, unless the run goes on by itself)
    std::istringstream on("# then own\n600 0 10 0 0 10 -5 70 0 0 0 0 0 14.5 50\n");
    const film::Path go = film::read_path(on, &bad);
    CHECK(go.then_own); CHECK(film::has(go, 10)); CHECK(film::has(go, 600)); CHECK_FALSE(film::has(go, 601));
    CHECK(std::abs(p.rows[1].hour - 14.6f) < 1e-4f);
    CHECK(std::abs(film::clock_at(p, 601, 0.0) - 50.1) < 1e-9);
    CHECK(std::abs(film::clock_at(p, 599, 0.0) - (50.0 - 1.0 / 480.0)) < 1e-9);      // (before it the clock runs up to it)
    CHECK(film::clock_at(p, 603, 0.0) > 50.1);
    CHECK(film::clock_at(film::Path{}, 5, 7.0) == 7.0);
    // (rows without them: as they were)
    std::istringstream old("10 0 10 0 0 10 -5 70 0 0 0 0 0\n"); const film::Path q = film::read_path(old, &bad);
    REQUIRE(q.rows.size() == 1); CHECK(q.rows[0].hour < 0.0f); CHECK(q.parts == 1); CHECK(film::clock_at(q, 10, 3.0) == 3.0);
}
