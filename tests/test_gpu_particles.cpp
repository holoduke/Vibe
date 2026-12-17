// GPU particles, the CPU's side (engine/gpu_particles.h): bursts packed into requests, rates.
#include <catch2/catch_test_macros.hpp>
#include "engine/gpu_particles.h"

using namespace vibe;

TEST_CASE("gpu particles: bursts pack into requests with running first numbers", "[gpup]") {
    gpup::set_ready(true);
    gpup::clear_queue();
    gpup::Burst a; a.kind = gpup::Dust; a.count = 10;
    gpup::Burst b; b.kind = gpup::Spark; b.count = 5;
    gpup::Burst c; c.kind = gpup::Smoke; c.count = 7;
    gpup::emit(a); gpup::emit(b); gpup::emit(c);
    std::vector<gpup::GpuRequest> r;
    const uint32_t n = gpup::pack(r, 1000, 16, 1);
    REQUIRE(n == 22);
    REQUIRE(r.size() == 3);
    CHECK(r[0].meta.x == 0);  CHECK(r[0].meta.y == 10); CHECK(r[0].meta.z == uint32_t(gpup::Dust));
    CHECK(r[1].meta.x == 10); CHECK(r[1].meta.y == 5);  CHECK(r[1].meta.z == uint32_t(gpup::Spark));
    CHECK(r[2].meta.x == 15); CHECK(r[2].meta.y == 7);
    CHECK(gpup::queued() == 0);                 // (drained)
    gpup::set_ready(false);
}

TEST_CASE("gpu particles: the frame's limits cut the last burst and drop the rest", "[gpup]") {
    gpup::set_ready(true);
    gpup::clear_queue();
    for (int i = 0; i < 4; ++i) { gpup::Burst b; b.count = 10; gpup::emit(b); }
    std::vector<gpup::GpuRequest> r;
    CHECK(gpup::pack(r, 25, 16, 2) == 25);      // 10 + 10 + 5, the fourth dropped
    REQUIRE(r.size() == 3);
    CHECK(r[2].meta.y == 5);
    for (int i = 0; i < 4; ++i) { gpup::Burst b; b.count = 1; gpup::emit(b); }
    CHECK(gpup::pack(r, 100, 2, 3) == 2);       // at most two requests
    gpup::set_ready(false);
}

TEST_CASE("nearby fire uses the idle smoke grid for one tick and keeps its embers", "[gpup]") {
    gpup::set_ready(true);
    gpup::clear_queue();
    gpup::FirePatch patch;
    const glm::vec3 eye(0, 1, 0);
    gpup::add_fire({42,0,0}, 1.f, 3.f, 0.f);
    CHECK_FALSE(gpup::claim_fire(eye, 28.f, patch));
    gpup::add_fire({5,0,0}, 1.f, 3.f, 0.f);
    CHECK(gpup::claim_fire(eye, 28.f, patch));
    CHECK(patch.pos.x == 5.f);
    CHECK(patch.intensity == 1.f);
    gpup::tick_fires(.3f);
    std::vector<gpup::GpuRequest> req;
    gpup::pack(req, 256, 64, 1);
    int near_embers = 0, far_flames = 0;
    for (const auto& r : req) {
        if (r.pos.x == 5.f) {
            CHECK(r.meta.z == gpup::Spark);
            CHECK(r.life.w == 1.f);
            ++near_embers;
        } else if (r.meta.z == gpup::Flame) ++far_flames;
    }
    CHECK(near_embers == 1);
    CHECK(far_flames == 1);
    // A car needs the grid this frame. The nearby patch resumes immediately.
    gpup::tick_fires(.1f);
    gpup::pack(req, 256, 64, 2);
    int flames = 0;
    for (const auto& r : req) if (r.meta.z == gpup::Flame) ++flames;
    CHECK(flames == 2);
    gpup::tick_fires(3.f);
    CHECK(gpup::fire_count() == 0);
    CHECK_FALSE(gpup::claim_fire(eye, 28.f, patch));
    gpup::clear_queue();
    gpup::set_ready(false);
}

TEST_CASE("gpu particles: nothing is queued while off", "[gpup]") {
    gpup::set_ready(false);
    gpup::clear_queue();
    gpup::Burst b; b.count = 3;
    gpup::emit(b);
    CHECK(gpup::queued() == 0);
}

TEST_CASE("gpu particles: a rate gives whole spawns and keeps the fraction", "[gpup]") {
    float acc = 0.0f;
    uint32_t total = 0;
    for (int i = 0; i < 100; ++i) total += gpup::take_rate(acc, 25.0f, 0.01f);   // 25 a second for 1 s
    CHECK(total >= 24); CHECK(total <= 25);
    CHECK(acc >= 0.0f); CHECK(acc < 1.0f);
    CHECK(gpup::take_rate(acc, -5.0f, 1.0f) == 0);
}
