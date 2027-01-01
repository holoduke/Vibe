// BUSTED (game/custody.h): where an arrested player wakes up, what it costs, the run through its phases - and that every
// machine goes through them the same way.
#include "game/arrest_scene.h"
#include "game/custody.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>
#include <utility>
#include <vector>

using namespace vibe::game;
namespace cu = vibe::game::custody;
namespace ar = vibe::game::arrest;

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

// ------------------------------------------------------------------------------------------------
// The arrest as it is seen (game/arrest_scene.h): hands up, turned away, the cuffs - before the caption
// ------------------------------------------------------------------------------------------------
TEST_CASE("arrest: the order - hands up, his back turned, the officer behind him, one cuff and then the other", "[custody][arrest]") {
    ar::Scene sc; sc.begin();
    REQUIRE(sc.up() == 0.0f);
    float dist = 2.2f, up_at = -1, turned_at = -1, there_at = -1, cuff_r = -1, cuff_l = -1, done_at = -1;
    for (float t = 0.0f; t < 20.0f && done_at < 0.0f; t += 1.0f / 60.0f) {
        if (sc.comes()) dist = std::max(dist - 1.2f / 60.0f, ar::kBehind);
        const bool done = sc.tick(1.0f / 60.0f, dist);
        if (up_at < 0 && sc.up() >= 1.0f) up_at = sc.t;
        if (turned_at < 0 && sc.turned() >= 1.0f) turned_at = sc.t;
        if (there_at < 0 && sc.there >= 0.0f) { there_at = sc.t; REQUIRE(sc.holsters()); }      // (no pistol in the hand that takes his wrist)
        if (cuff_r < 0 && sc.cuffed(1)) { cuff_r = sc.t; REQUIRE(sc.down(1) >= 1.0f); }          // (the hand is behind his back before it closes)
        if (cuff_l < 0 && sc.cuffed(0)) { cuff_l = sc.t; REQUIRE(sc.down(0) >= 1.0f); }
        if (sc.down(1) > 0.0f || sc.down(0) > 0.0f) REQUIRE(sc.there >= 0.0f);                    // (his hands stay up until somebody takes them)
        if (done) done_at = sc.t;
    }
    REQUIRE(up_at > 0.0f); REQUIRE(up_at < turned_at); REQUIRE(turned_at <= there_at + 0.2f);
    REQUIRE(there_at < cuff_r); REQUIRE(cuff_r < cuff_l); REQUIRE(cuff_l < done_at);
    REQUIRE(done_at < 7.0f);                                     // (a moment, not a film)
    REQUIRE(!sc.tick(1.0f / 60.0f, dist));                       // (said once)
}

TEST_CASE("arrest: an officer who cannot reach him, or is gone, holds nobody up", "[custody][arrest]") {
    for (float dist : { 5.0f, -1.0f }) {
        ar::Scene sc; sc.begin();
        int n = 0; float at = 0.0f;
        for (float t = 0.0f; t < 30.0f; t += 0.02f) if (sc.tick(0.02f, dist)) { ++n; at = sc.t; }
        REQUIRE(n == 1);
        REQUIRE(at <= ar::kWaitS + 0.05f);
        REQUIRE(!sc.cuffed(0)); REQUIRE(!sc.cuffed(1));
    }
    // (and the run has its own end, were the scene never to say so)
    cu::Run r; r.begin(cu::decide(1), true);
    REQUIRE(r.ph == cu::Phase::Held); REQUIRE(r.held()); REQUIRE(r.dim() == 0.0f); REQUIRE(r.black() == 0.0f);
    REQUIRE(play(r, 1.0f / 30.0f) == "desk say release done ");
    cu::Run q; q.begin(cu::decide(1), true);
    q.tick(0.1f); q.cuffed();
    REQUIRE(q.ph == cu::Phase::Busted); REQUIRE(q.t == 0.0f);
    q.cuffed(); q.tick(0.2f); q.cuffed();
    REQUIRE(q.t > 0.19f);                                        // (the second word changes nothing)
}

TEST_CASE("arrest: his hands go where arms can - not through him, without a jump, and end back to back", "[custody][arrest]") {
    for (int k = 0; k < 2; ++k) {
        const float s = k ? 1.0f : -1.0f;
        const glm::vec3 shoulder(0.19f * s, 1.45f, 0.02f);
        ar::Hand was = ar::held(k, 0.0f);
        REQUIRE(was.grip.y > 1.6f);                              // (seen: beside his head)
        for (float u = 0.0f; u <= 1.0f; u += 0.01f) {
            const ar::Hand h = ar::held(k, u);
            REQUIRE(glm::distance(h.grip, was.grip) < 0.03f);
            REQUIRE(glm::dot(h.fingers, was.fingers) > 0.97f);
            REQUIRE(glm::dot(h.palm, was.palm) > 0.97f);
            REQUIRE(std::abs(glm::dot(h.palm, h.fingers)) < 0.01f);                                     // (a hand: its palm beside its fingers, not along them)
            REQUIRE(glm::distance(ar::wrist(h), shoulder) < 0.60f);                                   // (an arm's reach: 29 + 27 cm and the shoulder's own play)
            const glm::vec2 body(h.grip.x / 0.20f, h.grip.z / 0.13f);
            if (h.grip.y < 1.45f) REQUIRE(glm::length(body) > 1.0f);                                  // (round his trunk)
            was = h;
        }
        REQUIRE(was.grip.z > 0.15f); REQUIRE(was.grip.y > 0.85f); REQUIRE(was.grip.y < 1.1f);
    }
    const ar::Hand l = ar::held(0, 1.0f), r = ar::held(1, 1.0f);
    REQUIRE(glm::distance(ar::wrist(l), ar::wrist(r)) < 0.16f);      // (the chain's length)
    // the officer's hand is on that wrist when the cuff closes
    ar::Scene sc; sc.begin(); sc.t = sc.there = 3.0f;
    for (int k : { 1, 0 }) {
        sc.t = sc.there + ar::kClick[k];
        REQUIRE(glm::distance(ar::officer(k, sc, ar::kBehind).grip, ar::wrist(ar::held(k, 1.0f))) < 0.07f);
    }
}
