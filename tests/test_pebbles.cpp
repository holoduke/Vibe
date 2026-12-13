// Pebbles off the wheels, the maths (engine/pebbles.h): what a wheel throws and which way, the arch, the bounce.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "engine/pebbles.h"
#include "engine/pebble_synth.h"

using namespace vibe;
using Catch::Approx;

namespace {
// A wheel on a dirt road, the car going along -z at `speed`, its tread at `tread`.
pebbles::Wheel wheel(float speed, float tread, float side = 0.0f) {
    pebbles::Wheel w;
    w.contact = true; w.loose = 1.0f; w.radius = 0.4f; w.width = 0.26f;
    w.centre = glm::vec3(0.0f, 0.4f, 0.0f);
    w.fw = glm::vec3(0.0f, 0.0f, -1.0f); w.up = glm::vec3(0.0f, 1.0f, 0.0f); w.out = glm::vec3(1.0f, 0.0f, 0.0f);
    w.vel = w.fw * speed + w.out * side;
    w.tread = tread;
    return w;
}
// The mean launch of the stones thrown clear.
glm::vec3 mean_throw(const pebbles::Wheel& w, float* up_max = nullptr) {
    const pebbles::Emission e = pebbles::emission(w);
    uint32_t s = 7u;
    glm::vec3 sum(0.0f);
    float top = -1e9f;
    for (int i = 0; i < 400; ++i) {
        float u[6];
        for (float& x : u) x = pebbles::rnd(s);
        const pebbles::Launch L = pebbles::launch(w, e, false, 0.01f, u);
        sum += L.vel; top = std::max(top, L.vel.y);
    }
    if (up_max) *up_max = top;
    return sum / 400.0f;
}
}  // namespace

TEST_CASE("pebbles: the budget and the sizes", "[pebbles]") {
    CHECK(pebbles::budget(0) == 0);
    CHECK(pebbles::budget(1) < pebbles::budget(2));
    CHECK(pebbles::budget(2) < pebbles::budget(3));
    CHECK(pebbles::size_of(0.0f) == Approx(pebbles::kSizeMin));
    CHECK(pebbles::size_of(1.0f) == Approx(pebbles::kSizeMax));
    CHECK(pebbles::size_of(0.5f) < 0.5f * (pebbles::kSizeMin + pebbles::kSizeMax));      // (many small, few big)
    CHECK(pebbles::distance_share(10.0f) == 1.0f);
    CHECK(pebbles::distance_share(200.0f) == 0.0f);
}

TEST_CASE("pebbles: which ground gives stones", "[pebbles]") {
    CHECK(pebbles::loose_of(0, false) == 0.0f);          // asphalt, paving
    CHECK(pebbles::loose_of(3, false) == 0.0f);          // snow
    CHECK(pebbles::loose_of(0, true) == 1.0f);           // a dirt road
    CHECK(pebbles::loose_of(4, false) > 0.5f);           // scree
    CHECK(pebbles::loose_of(1, false) > 0.0f);           // a little on grass
    CHECK(pebbles::loose_of(1, false) < 0.3f);
    pebbles::Wheel w = wheel(5.0f, 15.0f);
    w.loose = 0.0f;
    CHECK(pebbles::emission(w).rate == 0.0f);
    w.loose = 1.0f; w.contact = false;
    CHECK(pebbles::emission(w).rate == 0.0f);
}

TEST_CASE("pebbles: a rolling wheel throws few, a spinning or sliding one many", "[pebbles]") {
    const float still = pebbles::emission(wheel(0.0f, 0.0f)).rate;
    const float roll = pebbles::emission(wheel(15.0f, 15.0f)).rate;
    const float spin = pebbles::emission(wheel(3.0f, 14.0f)).rate;
    const float lock = pebbles::emission(wheel(14.0f, 0.0f)).rate;
    const float slide = pebbles::emission(wheel(8.0f, 8.0f, 9.0f)).rate;
    CHECK(still == 0.0f);
    CHECK(roll > 10.0f);                 // (a light, steady sprinkle)
    CHECK(roll < 70.0f);
    CHECK(spin > 3.5f * roll);
    CHECK(lock > 4.0f * roll);
    CHECK(slide > 3.0f * roll);
    // the load and the wet
    pebbles::Wheel w = wheel(3.0f, 14.0f);
    w.load = 0.4f;
    CHECK(pebbles::emission(w).rate < spin);
    w.load = 1.0f; w.wet = 1.0f;
    CHECK(pebbles::emission(w).rate < 0.5f * spin);
    // a rolling tread carries a share round; a locked wheel carries none
    CHECK(pebbles::emission(wheel(15.0f, 15.0f)).carry > 0.2f);
    CHECK(pebbles::emission(wheel(14.0f, 0.0f)).carry == 0.0f);
    CHECK(pebbles::emission(wheel(3.0f, 14.0f)).spin > 0.8f);
    CHECK(pebbles::emission(wheel(14.0f, 0.0f)).spin == 0.0f);
}

TEST_CASE("pebbles: the slip at the patch", "[pebbles]") {
    CHECK(glm::length(pebbles::slip_velocity(wheel(12.0f, 12.0f))) == Approx(0.0f).margin(1e-5f));
    CHECK(pebbles::slip_velocity(wheel(2.0f, 12.0f)).z == Approx(10.0f));        // spinning: the tread goes backwards (+z) over the ground
    CHECK(pebbles::slip_velocity(wheel(12.0f, 0.0f)).z == Approx(-12.0f));       // locked: forwards with the car
    CHECK(pebbles::slip_velocity(wheel(8.0f, 8.0f, 5.0f)).x == Approx(5.0f));    // a slide: sideways
}

TEST_CASE("pebbles: the launch is tangent to the tyre at the tread's speed", "[pebbles]") {
    const pebbles::Wheel w = wheel(0.0f, 10.0f);
    for (float deg : { 0.0f, 20.0f, 45.0f, 90.0f, 140.0f }) {
        const float th = glm::radians(deg);
        const glm::vec3 p = pebbles::tread_point(w, th, w.radius), v = pebbles::tread_velocity(w, th);
        CHECK(glm::length(p) == Approx(w.radius));
        CHECK(glm::length(v) == Approx(10.0f));
        CHECK(glm::dot(p, v) == Approx(0.0f).margin(1e-4f));         // tangent
    }
    // behind a wheel that turns forwards the tread rises; in reverse it rises ahead of the wheel
    CHECK(pebbles::tread_point(w, glm::radians(60.0f), 0.4f).z > 0.0f);
    CHECK(pebbles::tread_velocity(w, glm::radians(60.0f)).y > 0.0f);
    const pebbles::Wheel r = wheel(0.0f, -10.0f);
    CHECK(pebbles::tread_point(r, glm::radians(60.0f), 0.4f).z < 0.0f);
    CHECK(pebbles::tread_velocity(r, glm::radians(60.0f)).y > 0.0f);
    CHECK(pebbles::tread_velocity(r, 0.0f).z == Approx(-10.0f));
}

TEST_CASE("pebbles: the throw's direction from the slip", "[pebbles]") {
    // a driven wheel spinning: a rooster tail, backwards (+z) and up
    float top = 0.0f;
    const glm::vec3 spin = mean_throw(wheel(2.0f, 14.0f), &top);
    CHECK(spin.z > 3.0f);
    CHECK(spin.y > 1.5f);
    CHECK(top > 4.0f);
    CHECK(top < 8.0f);                   // (no stone leaves much faster than kThrowMax: the fan stays near the car)
    // rolling: few and LOW - barely moving over the ground
    const glm::vec3 roll = mean_throw(wheel(14.0f, 14.0f), &top);
    CHECK(roll.z < 0.0f);                // (a share goes along with the car: pinched out from under the tread)
    CHECK(glm::length(glm::vec2(roll.x, roll.z)) < 6.0f);
    CHECK(roll.y < 3.0f);
    CHECK(roll.y > 0.3f);                // (it pops up behind the wheel)
    // locked under braking: shoved forwards (-z) with the car, kicked up a little
    const glm::vec3 lock = mean_throw(wheel(14.0f, 0.0f));
    CHECK(lock.z < -4.0f);
    CHECK(lock.y > 0.5f);
    // sliding sideways (to +x): thrown to that side
    const glm::vec3 slide = mean_throw(wheel(6.0f, 6.0f, 9.0f));
    CHECK(slide.x > 3.0f);
    const glm::vec3 slide_l = mean_throw(wheel(6.0f, 6.0f, -9.0f));
    CHECK(slide_l.x < -2.5f);
    // reverse, spinning: the tail goes forwards
    const glm::vec3 rev = mean_throw(wheel(-2.0f, -14.0f));
    CHECK(rev.z < -3.0f);
    CHECK(rev.y > 1.5f);
}

TEST_CASE("pebbles: a carried stone starts on the tyre, in the arch, going up", "[pebbles]") {
    const pebbles::Wheel w = wheel(12.0f, 12.0f);
    const pebbles::Emission e = pebbles::emission(w);
    const pebbles::Arch A = pebbles::arch_of(w.radius, w.width);
    uint32_t s = 3u;
    for (int i = 0; i < 100; ++i) {
        float u[6];
        for (float& x : u) x = pebbles::rnd(s);
        const pebbles::Launch L = pebbles::launch(w, e, true, 0.01f, u);
        const float r = std::sqrt(L.pos.x * L.pos.x + L.pos.y * L.pos.y);
        CHECK(r >= A.r_tyre);
        CHECK(r < A.r_liner);
        CHECK(std::abs(L.pos.z) <= A.half_w);
        CHECK(L.pos.x < 0.0f);           // behind the wheel's middle
        CHECK(glm::length(L.vel) <= 12.5f);
    }
}

TEST_CASE("pebbles: the arch keeps a stone between tyre and liner until it drops out", "[pebbles]") {
    const pebbles::Wheel w = wheel(12.0f, 12.0f);
    const pebbles::Emission e = pebbles::emission(w);
    const pebbles::Arch A = pebbles::arch_of(w.radius, w.width);
    uint32_t s = 11u;
    int liner_hits = 0, left = 0, behind = 0;
    for (int i = 0; i < 200; ++i) {
        float u[6];
        for (float& x : u) x = pebbles::rnd(s);
        const float size = 0.012f;
        pebbles::Launch L = pebbles::launch(w, e, true, size, u);
        bool out = false;
        for (int k = 0; k < 1500 && !out; ++k) {
            const pebbles::ArchHit h = pebbles::arch_step(A, L.pos, L.vel, size, w.tread, glm::vec3(0.0f, -pebbles::kG, 0.0f), 0.001f, pebbles::rnd(s) * 2.0f - 1.0f);
            const float r = std::sqrt(L.pos.x * L.pos.x + L.pos.y * L.pos.y);
            // never inside the tyre, never through the liner, never through the body's side
            if (std::abs(L.pos.z) < A.half_w) CHECK(r >= A.r_tyre + 0.5f * size - 1e-3f);
            if (L.pos.y > A.y_open) CHECK(r <= A.r_liner + 1e-3f);
            CHECK(L.pos.z >= -A.inner);
            if (h.liner) ++liner_hits;
            out = h.out;
        }
        if (out) { ++left; if (L.pos.x < 0.0f) ++behind; }
    }
    CHECK(liner_hits > 100);             // they rattle
    CHECK(left > 170);                   // and most are out within a second and a half
    CHECK(behind > 0);
}

TEST_CASE("pebbles: the tyre drags a stone along", "[pebbles]") {
    const pebbles::Arch A = pebbles::arch_of(0.4f, 0.26f);
    // a stone dropped on top of a tyre that turns forwards leaves forwards
    glm::vec3 p(0.0f, 0.44f, 0.0f), v(0.0f, -4.0f, 0.0f);
    const pebbles::ArchHit h = pebbles::arch_step(A, p, v, 0.01f, 10.0f, glm::vec3(0.0f), 0.01f);
    CHECK(h.tyre);
    CHECK(v.x > 3.0f);                   // (friction by the blow: the harder it lands, the more of the tread's speed it takes)
    CHECK(v.x < 10.0f);
    CHECK(v.y > 0.0f);
}

TEST_CASE("pebbles: flight - gravity and a drag that takes small stones first", "[pebbles]") {
    auto range = [](float size) {
        glm::vec3 p(0.0f, 0.1f, 0.0f), v(12.0f, 6.0f, 0.0f);
        for (int i = 0; i < 2000 && p.y > 0.0f; ++i) pebbles::fly(p, v, size, glm::vec3(0.0f), 1.0f / 240.0f);
        return p.x;
    };
    const float vacuum = 2.0f * 12.0f * 6.0f / pebbles::kG;
    CHECK(range(0.04f) < vacuum + 0.5f);
    CHECK(range(0.04f) > 0.8f * vacuum);
    CHECK(range(0.005f) < range(0.04f) - 1.0f);
    CHECK(pebbles::drag_k(0.005f) > pebbles::drag_k(0.04f));
    // the step's size hardly matters
    glm::vec3 p1(0.0f), v1(10.0f, 5.0f, 0.0f), p2 = p1, v2 = v1;
    for (int i = 0; i < 30; ++i) pebbles::fly(p1, v1, 0.01f, glm::vec3(0.0f), 1.0f / 60.0f);
    for (int i = 0; i < 120; ++i) pebbles::fly(p2, v2, 0.01f, glm::vec3(0.0f), 1.0f / 240.0f);
    CHECK(glm::distance(p1, p2) < 0.08f);
}

TEST_CASE("pebbles: the bounce - restitution, friction, coming to rest", "[pebbles]") {
    const glm::vec3 n(0.0f, 1.0f, 0.0f);
    const pebbles::Ground dirt = pebbles::ground_of(4, true), grass = pebbles::ground_of(1, false);
    glm::vec3 v(6.0f, -5.0f, 0.0f);
    pebbles::Bounce b = pebbles::bounce(v, n, dirt);
    CHECK(b.speed == Approx(5.0f));
    CHECK_FALSE(b.rest);
    CHECK(v.y == Approx(dirt.e * 5.0f));
    CHECK(v.x < 6.0f);                   // friction took some
    CHECK(v.x > 0.0f);                   // never turned round
    // grass swallows it
    glm::vec3 vg(6.0f, -2.0f, 0.0f);
    CHECK(pebbles::bounce(vg, n, grass).rest);
    CHECK(vg.y == 0.0f);
    // going away from the ground: no bounce
    glm::vec3 va(1.0f, 2.0f, 0.0f);
    CHECK(pebbles::bounce(va, n, dirt).speed == 0.0f);
    CHECK(va.y == 2.0f);
    // on a slope the normal is the slope's
    const glm::vec3 ns = glm::normalize(glm::vec3(0.3f, 1.0f, 0.0f));
    glm::vec3 vs(0.0f, -6.0f, 0.0f);
    pebbles::bounce(vs, ns, dirt);
    CHECK(vs.x > 0.0f);                  // kicked down the slope
    // every bounce loses energy; a few and it rolls
    glm::vec3 p(0.0f, 1.0f, 0.0f), vv(4.0f, 0.0f, 0.0f);
    int bounces = 0;
    bool rest = false;
    for (int i = 0; i < 4000 && !rest; ++i) {
        pebbles::fly(p, vv, 0.02f, glm::vec3(0.0f), 1.0f / 240.0f);
        if (p.y < 0.0f) { p.y = 0.0f; rest = pebbles::bounce(vv, n, dirt).rest; ++bounces; }
    }
    CHECK(rest);
    CHECK(bounces >= 2);
    CHECK(bounces <= 6);
    // then it rolls to a stop
    bool stopped = false;
    float t = 0.0f;
    for (int i = 0; i < 2000 && !stopped; ++i) { stopped = pebbles::roll_step(p, vv, n, dirt, 1.0f / 120.0f); t += 1.0f / 120.0f; }
    CHECK(stopped);
    CHECK(t < 2.0f);
}

TEST_CASE("pebbles: a stone inside a car's box is put out and thrown back", "[pebbles]") {
    const glm::vec3 half(0.9f, 0.6f, 2.0f);
    glm::vec3 p(0.85f, 0.0f, 0.3f), v(-4.0f, 0.0f, 0.0f);
    CHECK(pebbles::box_bounce(p, v, half));
    CHECK(p.x == Approx(0.9f));
    CHECK(v.x > 0.0f);
    glm::vec3 po(1.2f, 0.0f, 0.0f), vo(-4.0f, 0.0f, 0.0f);
    CHECK_FALSE(pebbles::box_bounce(po, vo, half));
    CHECK(vo.x == -4.0f);
}

TEST_CASE("pebbles: the sounds are made, loud enough and not clipped", "[pebbles]") {
    const std::vector<int16_t> spray = pebble_synth::make_spray();
    CHECK(spray.size() == size_t(4 * tyre::kRate));
    int peak = 0;
    for (int16_t v : spray) peak = std::max(peak, std::abs(int(v)));
    CHECK(peak > 12000);
    CHECK(peak < 32000);
    for (int k = 0; k < 3; ++k) {
        const std::vector<int16_t> ping = pebble_synth::make_ping(k);
        CHECK(ping.size() > 4000u);
        CHECK(std::abs(int(ping.back())) < 300);        // (it has died away: no click at the end)
    }
}

TEST_CASE("pebbles: a burnout's fan lands near the car and stays low enough to be seen", "[pebbles]") {
    // the car stands, the rear tread goes 25 m/s: where the stones thrown clear come down, how high they get, how wide
    const pebbles::Wheel w = wheel(0.0f, 25.0f);
    const pebbles::Emission e = pebbles::emission(w);
    uint32_t s = 21u;
    int n = 0, near_car = 0, high = 0;
    float top = 0.0f, far = 0.0f, left = 0.0f, right = 0.0f;
    for (int i = 0; i < 400; ++i) {
        float u[6];
        for (float& x : u) x = pebbles::rnd(s);
        const float size = pebbles::size_of(pebbles::rnd(s));
        pebbles::Launch L = pebbles::launch(w, e, false, size, u);
        float peak = L.pos.y;
        for (int k = 0; k < 2000 && L.pos.y > 0.0f; ++k) { pebbles::fly(L.pos, L.vel, size, glm::vec3(0.0f), 1.0f / 240.0f); peak = std::max(peak, L.pos.y); }
        ++n;
        top = std::max(top, peak); far = std::max(far, L.pos.z);
        left = std::min(left, L.pos.x); right = std::max(right, L.pos.x);
        if (L.pos.z > 1.0f && L.pos.z < 7.0f) ++near_car;
        if (peak > 0.5f) ++high;
    }
    CHECK(near_car > n * 6 / 10);        // most land 1 - 7 m behind the wheel
    CHECK(far < 10.0f);                  // none far down the track
    CHECK(top > 1.0f);                   // the arcs' crown: over a metre ...
    CHECK(top < 2.0f);                   // ... and not into the sky
    CHECK(high > n / 4);                 // a good share rises over half a metre: clear of the dust at the ground
    CHECK(right - left > 3.0f);          // a fan, not a jet
}

TEST_CASE("pebbles: rolling on gravel at 60 km/h - a light sprinkle that pops up behind every wheel", "[pebbles]") {
    const pebbles::Wheel w = wheel(16.7f, 16.7f);
    const pebbles::Emission e = pebbles::emission(w);
    CHECK(e.rate > 50.0f);
    CHECK(e.rate < 80.0f);
    uint32_t s = 5u;
    float top = 0.0f, mean = 0.0f;
    for (int i = 0; i < 200; ++i) {
        float u[6];
        for (float& x : u) x = pebbles::rnd(s);
        pebbles::Launch L = pebbles::launch(w, e, false, 0.015f, u);
        float peak = L.pos.y;
        for (int k = 0; k < 2000 && L.pos.y > 0.0f; ++k) { pebbles::fly(L.pos, L.vel, 0.015f, glm::vec3(0.0f), 1.0f / 240.0f); peak = std::max(peak, L.pos.y); }
        top = std::max(top, peak); mean += peak / 200.0f;
    }
    CHECK(mean > 0.10f);                 // seen over the ground
    CHECK(top < 1.6f);
}
