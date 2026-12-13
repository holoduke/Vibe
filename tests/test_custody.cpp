// BUSTED (game/custody.h): where an arrested player wakes up, what it costs, the run through its phases - and that every
// machine goes through them the same way.
#include "game/custody.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>
#include <utility>
#include <vector>

using namespace vibe::game;
namespace cu = vibe::game::custody;

namespace {
std::string play(cu::Run& r, float dt, float* took = nullptr) {
    std::string log;
    float t = 0.0f;
    for (; t < 100.0f && r.active(); t += dt) {
        const cu::Step s = r.tick(dt);
        if (s.to_desk) log += "desk ";
        if (s.say) log += "say ";
        if (s.to_release) log += "release ";
        if (s.done) log += "done ";
    }
    if (took) *took = t;
    return log;
}
}  // namespace

TEST_CASE("custody: where he wakes up - the police station; outside the prison from four stars", "[custody]") {
    REQUIRE(cu::decide(1).where == cu::Where::Station);
    REQUIRE(cu::decide(3).where == cu::Where::Station);
    REQUIRE(cu::decide(4).where == cu::Where::Prison);
    REQUIRE(cu::decide(5).where == cu::Where::Prison);
    REQUIRE(cu::decide(0).stars == 1);
    REQUIRE(cu::decide(9).stars == 5);
}

TEST_CASE("custody: what it costs - a tenth of his money, a thousand at most; hours pass", "[custody]") {
    REQUIRE(cu::fine_of(0) == 0);
    REQUIRE(cu::fine_of(500) == 50);
    REQUIRE(cu::fine_of(9999) == 999);
    REQUIRE(cu::fine_of(10000) == 1000);
    REQUIRE(cu::fine_of(250000) == 1000);                          // (the cap)
    REQUIRE(cu::fine_of(-40) == 0);
    REQUIRE(cu::hour_after(9.0f) == 15.0f);
    REQUIRE(std::abs(cu::hour_after(21.5f) - 3.5f) < 1e-4f);        // (over midnight)
    REQUIRE(cu::kDisarmS > 60.0f);
}

TEST_CASE("custody: the run - the caption's moment, the fade, a look at the booking desk, outside; he is moved only in the dark", "[custody]") {
    cu::Run r;
    r.begin(cu::decide(2));
    REQUIRE(r.active());
    REQUIRE(r.held());
    REQUIRE(r.black() == 0.0f);
    float took = 0.0f;
    REQUIRE(play(r, 1.0f / 60.0f, &took) == "desk say release done ");
    REQUIRE(!r.active());
    REQUIRE(!r.held());
    REQUIRE(std::abs(took - (cu::kBustS + cu::kFadeS + cu::kBookingS + cu::kBlackS + cu::kFadeS)) < 0.2f);
    REQUIRE(took < 12.0f);                                         // (nobody is kept)
    cu::Run b; b.begin(cu::decide(1));
    bool dimmed = false, free_before_end = false;
    for (float t = 0.0f; t < 100.0f && b.active(); t += 0.01f) {
        const float black_before = b.black();
        if (b.ph == cu::Phase::Busted && b.t > 1.0f) { dimmed = dimmed || b.dim() > 0.99f; REQUIRE(b.black() == 0.0f); }
        const cu::Step s = b.tick(0.01f);
        if (s.to_desk || s.to_release) { REQUIRE(black_before > 0.97f); REQUIRE(b.black() > 0.97f); }
        if (s.say) REQUIRE(b.ph == cu::Phase::Booking);
        if (b.ph != cu::Phase::Out && b.active()) REQUIRE(b.held());
        if (b.ph == cu::Phase::Out && !b.held()) { free_before_end = true; REQUIRE(b.black() < 0.6f); }      // (the keys back as the picture comes back)
    }
    REQUIRE(dimmed);
    REQUIRE(free_before_end);
}

TEST_CASE("custody: the host and the player's own machine go through the same phases at the same seconds - whatever the frame rates", "[custody][determinism]") {
    // (the client is told the stars; the same rule gives the same place)
    const cu::Verdict host_v = cu::decide(4), client_v = cu::decide(host_v.stars);
    REQUIRE(client_v.where == host_v.where);
    cu::Run a, b;
    a.begin(host_v); b.begin(client_v);
    std::vector<std::pair<float, std::string>> ea, eb;
    const auto note = [](std::vector<std::pair<float, std::string>>& out, float t, const cu::Step& s) {
        if (s.to_desk) out.push_back({ t, "desk" });
        if (s.say) out.push_back({ t, "say" });
        if (s.to_release) out.push_back({ t, "release" });
        if (s.done) out.push_back({ t, "done" });
    };
    for (float t = 0.0f; t < 100.0f && a.active(); t += 0.05f) note(ea, t, a.tick(0.05f));
    for (float t = 0.0f; t < 100.0f && b.active(); t += 1.0f / 144.0f) note(eb, t, b.tick(1.0f / 144.0f));
    REQUIRE(ea.size() == 4);
    REQUIRE(eb.size() == ea.size());
    for (size_t i = 0; i < ea.size(); ++i) {
        REQUIRE(ea[i].second == eb[i].second);
        REQUIRE(std::abs(ea[i].first - eb[i].first) < 0.25f);
    }
    // a long frame (a hitch) does not skip a phase
    cu::Run h; h.begin(cu::decide(1));
    REQUIRE(play(h, 0.25f) == "desk say release done ");
}
