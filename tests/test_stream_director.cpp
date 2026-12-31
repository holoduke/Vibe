#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/stream_director.h"

using namespace vibe::director;
using glm::vec3;

TEST_CASE("the camera's speed looks ahead only when it travels", "[director]") {
    Motion m;
    vec3 p(0.0f);
    auto go = [&](float v, int frames) { for (int i = 0; i < frames; ++i) { p.x += v / 60.0f; m.update(p, 1.0f / 60.0f, false); } };
    go(5.0f, 120);
    CHECK(glm::length(m.lead()) == 0.0f);                          // on foot
    go(40.0f, 240);
    CHECK(m.lead().x == Catch::Approx(200.0f).margin(3.0f));       // a car: five seconds of road
    go(250.0f, 240);
    CHECK(m.lead().x == Catch::Approx(Motion::kAheadM).margin(2.0f));   // a jet: capped
    for (int i = 0; i < 100; ++i) {                                 // uneven frames: the way ahead stands still
        p.x += 250.0f * (i % 2 ? 0.030f : 0.006f);
        m.update(p, i % 2 ? 0.006f : 0.030f, false);               // (the step's own time and the clock's, a frame apart)
        CHECK(m.lead().x > 850.0f);
    }
    p.x += 5000.0f; m.update(p, 1.0f / 60.0f, true);                // another chart: the speed stands
    CHECK(m.lead().x > 800.0f);
    p.x += 5000.0f; m.update(p, 1.0f / 60.0f, false);               // fast travel: it does not
    CHECK(glm::length(m.lead()) == 0.0f);
}

TEST_CASE("distance to the path of the next seconds", "[director]") {
    const vec3 eye(0.0f), lead(900.0f, 0.0f, 0.0f);
    CHECK(swept_point(eye, lead, vec3(500, 0, 30)) == Catch::Approx(30.0f));
    CHECK(swept_point(eye, lead, vec3(-40, 0, 30)) == Catch::Approx(50.0f));       // behind: as it is now
    CHECK(swept_point(eye, vec3(0), vec3(500, 0, 0)) == Catch::Approx(500.0f));
    CHECK(swept_box(eye, lead, vec3(480, -5, 20), vec3(520, 5, 60)) == Catch::Approx(20.0f).margin(0.5f));
    CHECK(swept_box(eye, lead, vec3(1200, -5, -5), vec3(1300, 5, 5)) == Catch::Approx(300.0f).margin(0.5f));
    CHECK(swept_box(eye, lead, vec3(-300, -5, -5), vec3(-200, 5, 5)) == Catch::Approx(200.0f).margin(0.5f));
    CHECK(swept_box(eye, lead, vec3(400, -5, -5), vec3(500, 5, 5)) == Catch::Approx(0.0f).margin(0.5f));
}

TEST_CASE("one budget a frame: the most urgent first, nobody forgotten", "[director]") {
    Turns t;
    t.want(kPlaces, 400.0f); t.want(kCars, 10.0f);
    int places = 0, cars = 0;
    for (int f = 0; f < 60; ++f) {
        t.begin(20.0, false);
        double sum = 0.0;
        if (const double ms = t.turn(kPlaces, 2.0); ms > 0.0) { ++places; t.used(ms); sum += ms; }      // (asks first, is less urgent)
        if (const double ms = t.turn(kCars, 1.3); ms > 0.0) { ++cars; t.used(ms); sum += ms; }
        CHECK(sum <= t.total + Turns::kLeastMs);
    }
    CHECK(cars == 60);
    CHECK(places >= 60 / (Turns::kPatience + 2));
    // Everything in use by one: the others still come round.
    Turns u;
    for (int c = 0; c < kClients; ++c) u.want(Client(c), float(c));
    std::array<int, kClients> n{};
    for (int f = 0; f < 100; ++f) {
        u.begin(40.0, false);
        for (int c = 0; c < kClients; ++c) if (const double ms = u.turn(Client(c), 5.0); ms > 0.0) { ++n[size_t(c)]; u.used(5.0); }
    }
    for (int c : n) CHECK(c >= 100 / (Turns::kPatience + 2));
}

TEST_CASE("behind a journey's black screen the streamers get most of a frame, and only there", "[director]") {
    Turns t;
    t.begin(40.0, true, true);
    CHECK(t.total > 2.0 * Turns::budget_ms(40.0, true));
    CHECK(t.turn(kPackages, 14.0) == 14.0);
    t.begin(40.0, false);
    CHECK_FALSE(t.unseen);
    CHECK(t.total == Turns::budget_ms(40.0, false));
}

TEST_CASE("what came in stays a while, unless memory is short", "[director]") {
    CHECK_FALSE(may_leave(2.0, 1.0f));
    CHECK(may_leave(9.0, 1.0f));
    CHECK(may_leave(2.0, 0.8f));
}

TEST_CASE("distances shrink when memory is short and come back slowly", "[director]") {
    const auto MB = [](uint64_t v) { return v << 20; };
    Room r;
    for (int i = 0; i < 100; ++i) r.update(MB(15000), MB(5000), MB(1700), 0.1f);
    CHECK(r.scale == 1.0f);
    for (int i = 0; i < 20; ++i) r.update(MB(4000), MB(3600), MB(600), 0.1f);      // 616 MB for textures
    CHECK(r.scale == Catch::Approx(0.8f).margin(0.02f));
    const float at = r.scale;
    for (int i = 0; i < 100; ++i) r.update(MB(4300), MB(3600), MB(600), 0.1f);     // between the two: it rests
    CHECK(r.scale == at);
    for (int i = 0; i < 1000; ++i) r.update(MB(2000), MB(3600), MB(600), 0.1f);
    CHECK(r.scale == Room::kLeast);
    for (int i = 0; i < 1000; ++i) r.update(MB(15000), MB(5000), MB(1700), 0.1f);
    CHECK(r.scale == 1.0f);
}

TEST_CASE("a cinematic scene sees twice as far while there is plenty of memory", "[director]") {
    const auto MB = [](uint64_t v) { return v << 20; };
    Room r;
    r.most = Room::kFilm;
    for (int i = 0; i < 10; ++i) r.update(MB(15000), MB(5000), MB(1700), 0.1f);      // (there within a second)
    CHECK(r.scale == Room::kFilm);
    for (int i = 0; i < 10; ++i) r.update(MB(4000), MB(3600), MB(600), 0.1f);        // short: the extra goes first, and fast
    CHECK(r.scale <= 1.0f);
    CHECK(r.scale > 0.85f);
    for (int i = 0; i < 100; ++i) r.update(MB(15000), MB(5000), MB(1700), 0.1f);
    r.most = 1.0f;                                                                  // the scene is over
    r.update(MB(15000), MB(5000), MB(1700), 0.1f);
    CHECK(r.scale == 1.0f);
}

TEST_CASE("before a cut both this shot's places and the next one's are near", "[director]") {
    Second s;
    const auto from = [](glm::vec3 e) { return glm::distance(e, glm::vec3(1000.0f, 0.0f, 0.0f)); };
    CHECK(s.nearest(glm::vec3(0.0f), from) == 1000.0f);
    const auto was = s.key();
    s = { true, glm::vec3(990.0f, 0.0f, 0.0f) };
    CHECK(s.nearest(glm::vec3(0.0f), from) == 10.0f);
    CHECK(s.nearest(glm::vec3(1005.0f, 0.0f, 0.0f), from) == 5.0f);
    CHECK(s.key() != was);
}
