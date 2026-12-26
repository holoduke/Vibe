// The driver's neck (engine/driver_head.h): a rough road does not shake the seat view, a corner and a hill are followed.
#include <catch2/catch_test_macros.hpp>
#include "engine/driver_head.h"
using namespace vibe;
using driver_head::Head;
using driver_head::Shake;

namespace {
glm::quat pose(float yaw, float nod, float roll) {
    return glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(nod, glm::vec3(1, 0, 0)) * glm::angleAxis(roll, glm::vec3(0, 0, 1));
}
}

TEST_CASE("driver's head: bumps stay out of the picture at any frame rate", "[car][driver_head]") {
    for (float hz : { 30.0f, 60.0f, 144.0f }) {
        Head h; Shake body, view;
        const float dt = 1.0f / hz;
        float off = 0.0f;
        for (int i = 0; i < int(hz * 6.0f); ++i) {
            const float t = float(i) * dt, w = 6.2831853f * 4.0f;      // (four bumps a second, 1 degree and 3 cm)
            const glm::quat q = pose(0.4f, 0.0175f * std::sin(w * t), 0.0175f * std::sin(w * t * 1.3f));
            const glm::vec3 eye(0.0f, 0.03f * std::sin(w * t), -30.0f * t), v(0.0f, 0.03f * w * std::cos(w * t), -30.0f);
            h.step(eye, q, v, 0.0f, dt);
            if (t > 1.0f) { body.add(q, dt); view.add(h.q, dt); off = std::max(off, glm::length(h.p - eye)); }
        }
        CAPTURE(hz, body.rate(), view.rate(), off);
        CHECK(view.rate() < 0.15 * body.rate());
        CHECK(off < 0.07f);
    }
}

TEST_CASE("driver's head: it goes with the car - corner, hill, steady speed, a crash", "[car][driver_head]") {
    const float dt = 1.0f / 60.0f;
    Head h;
    for (int i = 0; i < 240; ++i) h.step({ 0, 0, -40.0f * float(i) * dt }, pose(0, 0, 0), { 0, 0, -40 }, 0.0f, dt);
    CHECK(glm::length(h.p - glm::vec3(0, 0, -40.0f * 239.0f * dt)) < 0.005f);      // (no drag behind at a steady speed)
    Head c;
    for (int i = 0; i < 180; ++i) c.step(glm::vec3(0), pose(0.6f * float(i) * dt, 0, 0), glm::vec3(0), 0.0f, dt);
    CHECK(glm::length(driver_head::turn_between(c.q, pose(0.6f * 179.0f * dt, 0, 0))) < 0.06f);      // (a corner: under 3.5 degrees late)
    Head u;
    for (int i = 0; i < 120; ++i) u.step(glm::vec3(0), pose(0, i > 0 ? 0.2f : 0.0f, 0), glm::vec3(0), 0.0f, dt);
    CHECK(glm::length(driver_head::turn_between(u.q, pose(0, 0.2f, 0))) < 0.01f);      // (up a hill: it settles)
    Head r; float worst = 0.0f;
    for (int i = 0; i < 180; ++i) { const glm::quat q = pose(0, 0, 4.0f * float(i) * dt); r.step(glm::vec3(0), q, glm::vec3(0), 1.0f, dt); worst = std::max(worst, glm::length(driver_head::turn_between(r.q, q))); }
    CHECK(worst < 0.35f);      // (rolling over: with the body)
}
