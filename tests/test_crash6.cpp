// Crashes round 6 (2026-12-14; docs/ARCHITECTURE.md "Crashes round 6"): the crumple zone's profile and two zones in series
// (engine/crumple.h), the kerb trip (engine/car_tilt.h) and a struck car's tilt on the wire (engine/car_tilt_net.h).
// The cage crashes themselves are in tests/test_crash4.cpp ("crash6: ...").
#include "engine/crumple.h"
#include "engine/car_tilt.h"
#include "engine/car_tilt_net.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>

using namespace vibe;

TEST_CASE("crash6: a crumple zone folds progressively, bottoms out, then holds", "[crash6]") {
    const crumple::Zone z = crumple::end_zone(1400.0f, 4.4f);
    CHECK(z.length > 0.8f); CHECK(z.length < 0.95f);
    float last = 0.0f;
    for (float c = 0.0f; c < z.length; c += 0.05f) { const float f = crumple::force(z, c); CHECK(f >= last); last = f; }
    // (the fold: 2 g at once, about 16 g at the zone's end; past it 8 times as steep; the cabin rigid)
    CHECK(crumple::force(z, 0.0f) / (1400.0f * 9.81f) > 1.5f);
    CHECK(crumple::force(z, z.length - 0.01f) / (1400.0f * 9.81f) < 18.0f);
    CHECK(crumple::force(z, z.length + 0.1f) > 1.7f * crumple::force(z, z.length));
    CHECK(crumple::force(z, z.length + crumple::kCabin + 0.01f) > 1e11f);
    // (each car's crush into a standing car of its weight - the energy of the closing shared by two equal zones)
    for (float kmh : { 30.0f, 60.0f, 90.0f }) {
        const float v = kmh / 3.6f, e = 0.125f * 1400.0f * v * v;      // (the reduced mass m/2: 1/2 (m/2) v2, half of it each)
        float c = 0.0f; while (crumple::energy(z, c) < e && c < 2.0f) c += 0.01f;
        std::printf("[crash6] one zone's crush for %.0f km/h into a standing equal car: %.2f m\n", double(kmh), double(c));
        if (kmh == 30.0f) { CHECK(c > 0.15f); CHECK(c < 0.4f); }
        if (kmh == 60.0f) { CHECK(c > 0.45f); CHECK(c < 0.75f); }
        if (kmh == 90.0f) { CHECK(c > 0.75f); CHECK(c < 1.1f); }
    }
}

TEST_CASE("crash6: two zones in series - the weaker folds first, the force is the same through both", "[crash6]") {
    const crumple::Zone hard = crumple::end_zone(2400.0f, 5.0f), soft = crumple::end_zone(1000.0f, 3.8f), door = crumple::side_zone(1400.0f);
    crumple::Pair p;
    for (int i = 0; i < 100; ++i) crumple::series_add(hard, soft, p, 0.01f);
    std::printf("[crash6] a 2400 kg nose into a 1000 kg nose, 1 m together: %.2f m and %.2f m\n", double(p.a), double(p.b));
    CHECK(p.b > p.a);                                                   // (the light car's softer zone gives more)
    CHECK(std::abs(p.a + p.b - 1.0f) < 1e-3f);
    CHECK(std::abs(crumple::force(hard, p.a) - crumple::force(soft, p.b)) < 0.1f * crumple::series_force(hard, soft, p) + 5000.0f);
    crumple::Pair q;
    for (int i = 0; i < 60; ++i) crumple::series_add(soft, door, q, 0.01f);
    std::printf("[crash6] a 1000 kg nose into a 1400 kg door, 0.6 m together: nose %.2f m, door %.2f m\n", double(q.a), double(q.b));
    CHECK(q.a > 0.0f); CHECK(q.b > 0.0f);
}

TEST_CASE("Shared crush conserves travel through a change of slope and a spent bumper", "[crash6][crumple]") {
    using namespace crumple;
    const Zone light=end_zone(950,4.6f),heavy=end_zone(2800,4.8f);
    Pair equal;
    series_add(light,light,equal,.001f);
    CHECK(std::abs(equal.a-.0005f)<1e-7f);
    CHECK(equal.a==equal.b);
    Pair p{travel(light)-.0003f,.30f};
    series_add(light,heavy,p,.001f);
    CHECK(p.a==travel(light));
    CHECK(std::abs(p.b-.3007f)<1e-6f);
    CHECK(series_force(light,heavy,p)==force(heavy,p.b));
    CHECK_FALSE(bottomed(light,heavy,p));
    series_add(light,heavy,p,1.f);
    CHECK(bottomed(light,heavy,p));
    CHECK(series_force(light,heavy,p)==kRigid);

    for (Zone z:{heavy,side_zone(1150),end_zone(1150,3.0f)}) {
        for (float d:{.005f,.68f,1.21f,1.36f,1.93f}) {
            Pair whole,split,mirror;
            series_add(light,z,whole,d);
            series_add(z,light,mirror,d);
            float previous=0;
            for (int i=0;i<97;++i) {
                const Pair before=split;
                series_add(light,z,split,d/97);
                REQUIRE(split.a>=before.a);
                REQUIRE(split.b>=before.b);
                const float f=series_force(light,z,split);
                REQUIRE(f>=previous);
                previous=f;
            }
            CAPTURE(d,z.mass,z.length,whole.a,whole.b);
            CHECK(std::abs(whole.a+whole.b-std::min(d,travel(light)+travel(z)))<2e-6f);
            CHECK(std::abs(whole.a-split.a)<4e-6f);
            CHECK(std::abs(whole.b-split.b)<4e-6f);
            CHECK(std::abs(whole.a-mirror.b)<2e-6f);
            CHECK(std::abs(whole.b-mirror.a)<2e-6f);
        }
    }
}

TEST_CASE("crash6: a kerb trips a car sliding sideways - over from about 33 km/h across", "[crash6]") {
    const car_tilt::Car c;
    auto over = [&](float v) {
        car_tilt::State s;
        car_tilt::kerb_trip(s, c, v);
        for (int i = 0; i < 2000 && !s.lying; ++i) car_tilt::step(s, c, 1.0f / 1000.0f);
        return s.lying;
    };
    CHECK(!over(2.5f));      // (under kKerbSpeed: nothing)
    CHECK(!over(4.5f));      // (rocks up on two wheels and back)
    CHECK(over(10.0f));      // (from about 9 m/s across: 33 km/h)
    CHECK(over(-10.0f));
}

TEST_CASE("crash6: a struck car's tilt round trip over the wire", "[crash6]") {
    car_tilt::State s; s.pitch = 0.12f; s.roll = -1.1f; s.wp = 0.5f; s.wr = -4.2f; s.lying = false;
    float a[3], b[3];
    car_tilt_net::pack(s, a, b);
    car_tilt::State r;
    REQUIRE(car_tilt_net::unpack(a, b, r));
    CHECK(r.pitch == s.pitch); CHECK(r.roll == s.roll); CHECK(r.wp == s.wp); CHECK(r.wr == s.wr); CHECK(r.lying == s.lying);
    s.lying = true; s.roll = 3.14159f; car_tilt_net::pack(s, a, b);
    REQUIRE(car_tilt_net::unpack(a, b, r)); CHECK(r.lying);
    a[1] = 50.0f; CHECK_FALSE(car_tilt_net::unpack(a, b, r));      // (not a tilt: the receiver keeps its own)
}

#include "engine/car_damage.h"
#include <glm/vec3.hpp>
#include <glm/gtc/matrix_transform.hpp>
TEST_CASE("crash7: a bent wheel mount turns the wheel - camber and toe from the cage", "[crash7]") {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= 10; ++i) for (int k = 0; k <= 22; ++k) { pts.push_back({ -0.9f + 0.18f * float(i), 0.2f, -2.2f + 0.2f * float(k) }); pts.push_back({ -0.9f + 0.18f * float(i), 1.4f, -2.2f + 0.2f * float(k) }); }
    car_damage::State s;
    s.cage = car_damage::build_cage(pts.data(), pts.size(), { -0.9f, 0.2f, -2.2f }, { 0.9f, 1.4f, 2.2f });
    REQUIRE(s.cage.valid());
    const glm::vec3 wheel[4] = { { -0.8f, 0.35f, -1.4f }, { 0.8f, 0.35f, -1.4f }, { -0.8f, 0.35f, 1.4f }, { 0.8f, 0.35f, 1.4f } };
    car_damage::align_from_bend(s, wheel);
    for (int w = 0; w < 4; ++w) { CHECK(s.align[w].camber == 0.0f); CHECK(s.align[w].toe == 0.0f); }
    // (the front left's lower corner at its station pushed in 15 cm: its wheel's foot goes in - camber)
    int best = 0; for (int st = 1; st < s.cage.stations; ++st) if (std::abs(s.cage.rest[size_t(4 * st)].z + 1.4f) < std::abs(s.cage.rest[size_t(4 * best)].z + 1.4f)) best = st;
    s.cage.pos[size_t(4 * best)].x += 0.15f;
    car_damage::align_from_bend(s, wheel);
    std::printf("[crash7] the front left mount in 0.15 m at its foot: camber %.1f deg, toe %.1f deg\n", double(s.align[0].camber * 57.3f), double(s.align[0].toe * 57.3f));
    CHECK(std::abs(s.align[0].camber) > 0.05f);
    CHECK(s.align[1].camber == 0.0f);
}

TEST_CASE("crash8: the drawn dent is the physical crush - two crushed cages meet, not overlap", "[crash8]") {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= 10; ++i) for (int k = 0; k <= 22; ++k) { pts.push_back({ -0.9f + 0.18f * float(i), 0.2f, -2.2f + 0.2f * float(k) }); pts.push_back({ -0.9f + 0.18f * float(i), 1.4f, -2.2f + 0.2f * float(k) }); }
    const car_damage::Cage built = car_damage::build_cage(pts.data(), pts.size(), { -0.9f, 0.2f, -2.2f }, { 0.9f, 1.4f, 2.2f });
    for (float d : { 0.3f, 0.8f, 1.5f }) {
        car_damage::Cage a = built, b = built;
        // (a at the origin, its nose -z; b ahead of it facing it - its nose +z in a's frame: centres 4.4 - d apart)
        const glm::mat4 A(1.0f);
        const glm::mat4 B = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -(4.4f - d))) * glm::rotate(glm::mat4(1.0f), 3.14159265f, glm::vec3(0.0f, 1.0f, 0.0f));
        const float before = car_damage::cage_overlap(a, A, b, B);
        car_damage::crush_plane(a, { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.8f, -2.2f }, 0.5f * d, 1.1f);
        car_damage::crush_plane(b, { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.8f, -2.2f }, 0.5f * d, 1.1f);
        const float after = car_damage::cage_overlap(a, A, b, B);
        std::printf("[crash8] two cages %.1f m into each other: overlap %.3f m, each crushed %.2f m flat: %.3f m\n", double(d), double(before), double(0.5f * d), double(after));
        CHECK(before > 0.2f);
        CHECK(after < 0.03f);
    }
}

TEST_CASE("crash9: an offset footprint - crushed where the other is, tapering, the rest as built; the two meet", "[crash9]") {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= 10; ++i) for (int k = 0; k <= 22; ++k) { pts.push_back({ -0.9f + 0.18f * float(i), 0.2f, -2.2f + 0.2f * float(k) }); pts.push_back({ -0.9f + 0.18f * float(i), 1.4f, -2.2f + 0.2f * float(k) }); }
    const car_damage::Cage built = car_damage::build_cage(pts.data(), pts.size(), { -0.9f, 0.2f, -2.2f }, { 0.9f, 1.4f, 2.2f });
    // (a at the origin nose -z; b ahead, facing it, 1.1 m to a's right: the footprint across a's nose is x 0.2 .. 0.9)
    const float off = 1.1f, d = 0.8f;
    car_damage::Cage a = built, b = built;
    const glm::mat4 A(1.0f);
    const glm::mat4 B = glm::translate(glm::mat4(1.0f), glm::vec3(off, 0.0f, -(4.4f - d))) * glm::rotate(glm::mat4(1.0f), 3.14159265f, glm::vec3(0.0f, 1.0f, 0.0f));
    const float before = car_damage::cage_overlap(a, A, b, B);
    car_damage::crush_footprint(a, { 0.0f, 0.0f, -1.0f }, { 1.0f, 0.0f, 0.0f }, off - 0.9f, 0.9f, 0.3f, d);      // (each by the overlap at its own corner in the footprint: a face is straight between two corners, the two slanted faces then clear each other)
    // (b's frame is turned half round about its own middle: world x 0.2 .. 0.9 is its x 0.9 .. 0.2 - the same span)
    car_damage::crush_footprint(b, { 0.0f, 0.0f, -1.0f }, { 1.0f, 0.0f, 0.0f }, off - 0.9f, 0.9f, 0.3f, d);
    const float after = car_damage::cage_overlap(a, A, b, B);
    float far = 0.0f;
    for (size_t i = 0; i < a.pos.size(); ++i) if (a.rest[i].x < off - 0.9f - 0.3f) far = std::max(far, glm::distance(a.pos[i], a.rest[i]));
    std::printf("[crash9] offset cages %.1f m in: overlap %.3f m, crushed on the footprint: %.3f m; the far side moved %.3f m\n", double(d), double(before), double(after), double(far));
    CHECK(before > 0.2f);
    CHECK(after < 0.03f);
    CHECK(far == 0.0f);
}
