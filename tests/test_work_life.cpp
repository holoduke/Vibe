// What people do with their hands (src/npc/work_life.h).
#include "npc/work_life.h"
#include "npc/work_reach.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

using namespace vibe::npc;

TEST_CASE("a mechanic does all there is to do, and never one thing twice in a row", "[work_life]") {
    for (uint32_t who = 1; who < 60; ++who) {
        std::set<std::string> seen; std::string last;
        for (int k = 0; k < 8; ++k) {
            const std::string now = worklife::seeing_to(who, 5000.0 + worklife::kSeeFor * k);
            CHECK(now != last); last = now; seen.insert(now);
        }
        CHECK(int(seen.size()) == worklife::kSees);
    }
}

TEST_CASE("a squad does the same exercise at the same moment, and all of them in turn", "[work_life]") {
    std::set<std::string> seen;
    for (double t = 0.0; t < worklife::kDrillFor * worklife::kDrills; t += worklife::kDrillFor) seen.insert(worklife::drill(t + 1.0));
    CHECK(int(seen.size()) == worklife::kDrills);
    CHECK(std::string(worklife::drill(100.0)) == worklife::drill(100.0));
}

TEST_CASE("a broom goes with the sweeping, a rake with the raking, nothing with the rest", "[work_life]") {
    CHECK(worklife::shaft(worklife::kSweep) == 1);
    CHECK(worklife::shaft(worklife::kRake) == 2);
    CHECK(worklife::shaft(worklife::kFit) == 0);
    CHECK(worklife::shaft("") == 0);
}

TEST_CASE("work: up to the thing he sees to, and only a look where there is none", "[work_life]") {
    namespace wr = vibe::npc::workreach;
    const glm::vec3 ahead(0.0f, 0.0f, -1.0f);
    // a wall `off` metres ahead, `high` metres high; one can walk to 35 cm before it
    auto run = [&](float off, float high) {
        auto clear = [=](glm::vec3 a, glm::vec3 b) { return a.y > high || -b.z < off; };
        auto walk = [=](glm::vec3, glm::vec3 b) { return -b.z < off - 0.35f; };
        return wr::plan(glm::vec3(0.0f), ahead, clear, walk);
    };
    CHECK(run(0.6f, 3.0f).what == wr::Do::Stay);
    for (const float off : { 1.0f, 1.7f, 2.6f, 3.1f }) for (const float high : { 0.7f, 1.2f, 3.0f }) {      // (a pump, a bench, a tank)
        const auto p = run(off, high);
        REQUIRE(p.what == wr::Do::StepUp);
        CHECK(-p.to.z == Catch::Approx(off - wr::kStand).margin(0.03f));
    }
    CHECK(run(4.5f, 3.0f).what == wr::Do::LookOnly);
    CHECK(run(2.0f, 0.3f).what == wr::Do::LookOnly);      // (a kerb is not what he came for)
    // something in the way: not walked through, and no work from a metre and a half off
    CHECK(wr::plan(glm::vec3(0.0f), ahead, [](glm::vec3, glm::vec3 b) { return -b.z < 2.0f; }, [](glm::vec3, glm::vec3 b) { return -b.z < 0.5f; }).what == wr::Do::LookOnly);
}
