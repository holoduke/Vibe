// GPU particles, the CPU's side (engine/gpu_particles.h): bursts packed into requests, rates.
#include <catch2/catch_test_macros.hpp>
#include "engine/gpu_particles.h"
#include "engine/fire_plume.h"

using namespace vibe;

TEST_CASE("water consumes ground fire fuel without advancing the flame or smoke clock", "[fire][gpup]") {
    gpup::set_ready(true);
    gpup::clear_queue();
    const glm::vec3 at(80.f, 3.f, 11.f);
    gpup::add_fire(at, 1.f, 20.f, at.y);
    gpup::tick_fires(.25f);
    std::vector<gpup::FirePatch> fires;
    gpup::fire_candidates(at, 1.f, 0, fires);
    REQUIRE(fires.size() == 1);
    const auto lit = fires.front();
    gpup::cool_fire(lit.id, 76.f);
    gpup::fire_candidates(at, 1.f, 0, fires);
    REQUIRE(fires.size() == 1);
    const auto wet = fires.front();
    CHECK(wet.age == lit.age);
    CHECK(wet.intensity > 0.f);
    CHECK(wet.intensity < lit.intensity);
    CHECK(std::abs(fire_plume::fuel(wet).smoke - fire_plume::fuel(lit).smoke * wet.intensity) < 1e-5f);
    gpup::tick_fires(.25f);
    gpup::fire_candidates(at, 1.f, 0, fires);
    REQUIRE(fires.size() == 1);
    CHECK(fires[0].age == .5f);
    gpup::cool_fire(lit.id, 25.f);
    gpup::tick_fires(.01f);
    gpup::fire_candidates(at, 1.f, 0, fires);
    CHECK(fires.empty());
    gpup::clear_queue();
    gpup::set_ready(false);
}

TEST_CASE("a vehicle fire bends into the passing air relative to each vent", "[gpup][smoke][fireflow]") {
    const glm::vec3 still(0.f), up(0.f, 3.f, 0.f);
    auto parked = fire_plume::airflow(still, still);
    CHECK(parked.jet(up) == up);
    const glm::vec3 drive(20, 0, 0);
    auto fast = fire_plume::airflow(drive, still);
    auto slow = fire_plume::airflow(.1f * drive, still);
    CHECK(fast.jet(up).x > 0.f);
    CHECK(fast.jet(up).x < drive.x - 8.f);
    CHECK(fast.jet(up).y < slow.jet(up).y);
    CHECK(fast.jet(up).y > 0.f);
    CHECK(fast.slip.x < slow.slip.x);
    CHECK(fire_plume::airflow(-drive, still).slip == -fast.slip);
    CHECK(fire_plume::airflow(drive, drive).jet(up) == drive + up);
    auto sideways = fire_plume::airflow({0, 2, 12}, {4, 0, 0});
    CHECK(sideways.slip.x > 0.f);
    CHECK(sideways.slip.z < 0.f);
    CHECK(sideways.slip.y == 0.f);
    CHECK(glm::length(fire_plume::airflow(10.f * drive, still).slip) < 12.5f);

    const glm::vec3 back_axis(1,0,0);
    const auto hood = fast.over_bonnet(-back_axis, .65f, 4.f);
    CHECK(hood.slip.y > 3.f);
    CHECK(fast.over_bonnet(back_axis, .65f, 4.f).slip.y == 0.f);
    CHECK(fast.over_bonnet({0,0,1}, .65f, 4.f).slip.y == 0.f);
    smokevol::Source source;
    hood.inject(source, up);
    CHECK(source.fire_flow == glm::vec4(hood.slip, hood.strength));
    CHECK(source.throw_vel == hood.jet(up));

    smokevol::Box car{};
    car.c = still;
    car.spin = 2.f;
    auto front = fire_plume::airflow(smokevol::body_velocity(car,{0,0,-2}), still);
    CHECK(fire_plume::vent_airflow(car.vel, still, car.spin, {0,0,-2}).slip == front.slip);
    CHECK(fire_plume::vent_airflow(car.vel, still, 10.f, {0,0,-2}).slip ==
          fire_plume::vent_airflow(car.vel, still, 6.f, {0,0,-2}).slip);
    auto back = fire_plume::airflow(smokevol::body_velocity(car,{0,0,2}), still);
    CHECK(front.slip.x > 0.f);
    CHECK(back.slip.x < 0.f);
}

TEST_CASE("flame requests preserve emitter velocity separately from world motion", "[gpup][fireflow]") {
    gpup::set_ready(true);
    gpup::clear_queue();
    gpup::Burst b;
    b.kind = gpup::Flame;
    b.opacity = .42f;
    const glm::vec3 drive(-18, .5f, 6);
    fire_plume::airflow(drive, glm::vec3(0)).launch(b, 3.f, .8f);
    gpup::emit(b);
    gpup::Burst ground;
    ground.kind = gpup::Flame;
    gpup::emit(ground);
    gpup::Burst dust;
    dust.kind = gpup::Dust;
    dust.color = {.1f,.2f,.3f};
    gpup::emit(dust);
    std::vector<gpup::GpuRequest> req;
    gpup::pack(req, 32, 16, 1);
    gpup::set_ready(false);
    REQUIRE(req.size() == 3);
    CHECK(req[0].color == glm::vec4(drive, b.opacity));
    CHECK(glm::dot(glm::vec3(req[0].vel) - drive, drive) < 0.f);
    CHECK(req[0].life.x < .5f);
    CHECK(glm::vec3(req[1].color) == glm::vec3(0));
    CHECK(glm::vec3(req[2].color) == dust.color);
}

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

TEST_CASE("crash fires follow the excavated floor and keep the original blast identity", "[gpup][smoke][crater]") {
    gpup::set_ready(true);
    gpup::clear_queue();
    const glm::vec3 impact(5.f, 31.f, 2.f);
    gpup::add_fire(impact, 1.75f, 4.f, 28.f, gpup::FireAnchor::Terrain);
    gpup::add_fire({20, 32, 2}, 1.f, 4.f, 31.f);
    std::vector<gpup::FirePatch> fires;
    gpup::fire_candidates(impact, 80.f, 0, fires);
    REQUIRE(fires.size() == 2);
    CHECK(fires[0].pos.y == 28.f);
    CHECK(fires[0].floor_y == 28.f);
    const auto id = fires[0].id;

    // A streamed terrain update deepens the hole while the neighbouring wreck stays put.
    gpup::refresh_ground_fires([](float x, float z) {
        CHECK(x == 5.f);
        CHECK(z == 2.f);
        return 25.f;
    });
    gpup::fire_candidates(impact, 80.f, id, fires);
    REQUIRE(fires.size() == 2);
    CHECK(fires[0].id == id);
    CHECK(fires[0].pos.y == 25.f);
    CHECK(fires[0].floor_y == 25.f);
    CHECK(fire_plume::fuel(fires[0]).patch.y < 26.f);
    CHECK(fire_plume::soot(fires[0]).patch.y < 27.f);
    CHECK(fires[1].pos.y == 32.f);
    CHECK(fires[1].floor_y == 31.f);

    gpup::tick_fires(.3f);
    std::vector<gpup::GpuRequest> req;
    gpup::pack(req, 256, 64, 1);
    bool flame = false;
    for (const auto& r : req) if (r.pos.x == impact.x) {
        CHECK(r.life.z == 25.f);
        if (r.meta.z == gpup::Flame) {
            CHECK(r.pos.y < 26.f);
            flame = true;
        }
    }
    CHECK(flame);
    CHECK(gpup::claim_fire(fires[0]));
    CHECK(gpup::fluid_fire_at(impact));
    gpup::tick_fires(5.f);
    gpup::clear_queue();
    gpup::set_ready(false);
}

TEST_CASE("a fire born after grid placement does not leak a long-lived sprite", "[gpup][smoke]") {
    gpup::set_ready(true);
    gpup::clear_queue();
    gpup::add_fire({2,0,0},2.f,2.f,0.f);
    gpup::tick_fires(.1f);
    std::vector<gpup::FirePatch> fires;
    gpup::fire_candidates({0,0,0},100.f,0,fires);
    REQUIRE(fires.size() == 1);
    REQUIRE(gpup::claim_fire(fires[0]));
    gpup::tick_fires(.1f);
    gpup::tick_fires(.1f); // one missed claim
    std::vector<gpup::GpuRequest> req;
    gpup::pack(req,512,128,1);
    REQUIRE_FALSE(req.empty());
    for (const auto& r : req) CHECK(r.meta.z != gpup::Smoke);
    gpup::tick_fires(.1f);
    gpup::pack(req,512,128,2);
    bool smoke = false;
    for (const auto& r : req) smoke |= r.meta.z == gpup::Smoke;
    CHECK(smoke);
    gpup::tick_fires(2.f);
    gpup::clear_queue();
    gpup::set_ready(false);
}

TEST_CASE("several fires share the vehicle field and suppress only their own smoke sprites", "[gpup][smoke]") {
    gpup::set_ready(true);
    gpup::clear_queue();
    std::vector<gpup::FirePatch> fires;
    const glm::vec3 eye(0,1,0);
    for (float x : {148.f,42.f,7.f,5.f}) gpup::add_fire({x,0,0},1.f,4.f,0.f);
    gpup::fire_candidates(eye,fire_plume::kRange,0,fires);
    REQUIRE(fires.size() == 4);
    CHECK(fires.front().pos.x == 5.f);
    const auto held = fires[1].id;
    gpup::fire_candidates(eye,fire_plume::kRange,held,fires);
    CHECK(fires.front().id == held);

    smokevol::Inputs sv;
    sv.volume = sv.on = true;
    sv.src.resize(4);
    sv.wheels = 4;
    fire_plume::feed(sv,fires,0);
    REQUIRE(sv.src.size() == 10);
    CHECK(sv.wheels == 4);
    for (int i=0;i<3;++i) {
        const auto& fuel = sv.src[4+i];
        const auto& plume = sv.src[7+i];
        CHECK(fuel.kind == smokevol::KFlame);
        CHECK(plume.kind == smokevol::KEngine);
        CHECK(plume.soot > .8f);
        CHECK(plume.heat > 0.f);
        CHECK(plume.patch.y > fuel.patch.y);
        CHECK(plume.throw_vel.y > 0.f);
        CHECK(gpup::fluid_fire_at(fires[i].pos));
    }
    CHECK_FALSE(gpup::fluid_fire_at(fires.back().pos));
    gpup::tick_fires(.3f);
    std::vector<gpup::GpuRequest> req;
    gpup::pack(req,512,128,1);
    int sparks=0, fallback=0;
    for (const auto& r : req) {
        if (r.meta.z == gpup::Spark) ++sparks;
        else { CHECK(r.pos.x == 148.f); ++fallback; }
    }
    CHECK(sparks == 4);
    CHECK(fallback == 2);
    CHECK(gpup::fluid_fire_at({42,0,0}));

    // One remaining source fits a single fire. Unserved fires keep their fallback.
    sv.src.resize(smokevol::kMaxSources-1);
    fire_plume::feed(sv,fires,0);
    CHECK(sv.src.size() == smokevol::kMaxSources);
    CHECK(sv.src.back().kind == smokevol::KFlame);
    gpup::tick_fires(.3f);
    CHECK(gpup::fluid_fire_at(fires.front().pos));
    CHECK_FALSE(gpup::fluid_fire_at(fires[1].pos));
    gpup::tick_fires(5.f);
    CHECK(gpup::fire_count() == 0);
    CHECK_FALSE(gpup::claim_fire(fires.front()));
    gpup::clear_queue();
    gpup::set_ready(false);
}

TEST_CASE("an anchored ground fire enters the solver once and keeps its embers", "[gpup]") {
    gpup::set_ready(true);
    gpup::clear_queue();
    std::vector<gpup::FirePatch> fires;
    const glm::vec3 eye(0, 1, 0);
    gpup::add_fire({42,0,0}, 1.f, 3.f, 0.f);
    gpup::fire_candidates(eye,28.f,0,fires);
    CHECK(fires.empty());
    gpup::add_fire({5,0,0}, 1.f, 3.f, 0.f);
    gpup::fire_candidates(eye,28.f,0,fires);
    REQUIRE(fires.size() == 1);
    const auto patch = fires.front();
    smokevol::Inputs sv;
    sv.on = sv.volume = true;
    smokevol::Box wreck;
    wreck.c = {5.f,.89f,0.f};
    wreck.half = {1.f,.56f,2.f};
    sv.boxes.push_back(wreck);
    CHECK(smokevol::in_body(wreck,fire_plume::soot(patch).patch));
    sv.src.push_back(fire_plume::fuel(patch));
    sv.wheels = 1;
    fire_plume::feed(sv,fires,patch.id);
    REQUIRE(sv.src.size() == 2);
    CHECK(sv.src[1].kind == smokevol::KEngine);
    CHECK_FALSE(smokevol::in_body(wreck,sv.src[1].patch));
    CHECK_FALSE(gpup::claim_fire(patch));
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
    CHECK_FALSE(gpup::claim_fire(patch));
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
