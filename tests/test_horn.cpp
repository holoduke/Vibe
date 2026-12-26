// The horn (npc/horn.h, engine/horn_synth.h) and the crash people come to look at (npc/crash_sites.h, crowd.h "A WRECK"),
// 2026-12-26.
#include "engine/horn_synth.h"
#include "npc/crash_sites.h"
#include "npc/crowd.h"
#include "npc/horn.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>
#include <vector>

namespace hn = vibe::npc::horn;
namespace npc = vibe::npc;

namespace {
struct Told { int blasts = 0; float first = -1.0f, sounding = 0.0f; };
Told drive(hn::Driver& d, const hn::Seen& s, float patience, float secs, float dt = 1.0f / 120.0f) {
    Told t; bool was = d.on > 0.0f;
    for (float x = 0.0f; x < secs; x += dt) {
        const bool on = hn::step(d, s, patience, dt);
        if (on && !was) { if (t.first < 0.0f) t.first = x; ++t.blasts; }
        if (on) t.sounding += dt;
        was = on;
    }
    return t;
}
}

TEST_CASE("a driver held up waits, taps, insists - and gives up", "[horn]") {
    for (float p : { 0.6f, 1.0f, 1.6f }) {
        hn::Driver d;
        const Told t = drive(d, { 0.0f, true, false }, p, 90.0f);
        CHECK(std::abs(t.first - hn::kFirst * p) < 0.05f);
        CHECK(t.blasts == hn::kTimes + 1);                 // (the second is two taps)
        CHECK(t.sounding < 5.0f);                          // (a minute and a half of standing in the way)
    }
    // nobody in the way: an ordinary queue, a red light
    hn::Driver q; CHECK(drive(q, { 0.0f, false, false }, 0.6f, 120.0f).blasts == 0);
    // a step aside and back does not begin it anew; a free road does
    hn::Driver d; drive(d, { 0.0f, true, false }, 1.0f, 90.0f);
    drive(d, { 0.0f, false, false }, 1.0f, 3.0f);
    CHECK(drive(d, { 0.0f, true, false }, 1.0f, 20.0f).blasts == 0);
    drive(d, { 8.0f, false, false }, 1.0f, 2.0f);
    CHECK(drive(d, { 0.0f, true, false }, 1.0f, 3.0f).blasts == 1);
}

TEST_CASE("a driver who brakes hard for a player sounds it once; a gentle stop is silent at any frame rate", "[horn]") {
    for (float dt : { 1.0f / 30.0f, 1.0f / 144.0f }) for (bool hard : { false, true }) {
        hn::Driver d; int n = 0; bool was = false;
        float v = 14.0f; const float a = hard ? 7.5f : 2.5f;
        for (float t = 0.0f; t < 8.0f; t += dt) {
            if (t > 1.0f) v = std::max(0.0f, v - a * dt);
            const bool on = hn::step(d, { v, false, true }, 1.0f, dt);
            n += on && !was; was = on;
        }
        CHECK(n == (hard ? 1 : 0));
    }
    // braking for something that is no player's: nothing
    hn::Driver d; bool any = false; float v = 14.0f;
    for (int i = 0; i < 400; ++i) { v = std::max(0.0f, v - 0.08f); any = any || hn::step(d, { v, false, false }, 1.0f, 0.01f); }
    CHECK_FALSE(any);
}

TEST_CASE("what is in a car's way: ahead of it, in its lane", "[horn]") {
    // (yaw 0 looks to -z)
    CHECK(hn::ahead({ 0, 0 }, 0.0f, { 0.5f, -6.0f }, 1.0f, 12.0f, 1.5f) > 5.9f);
    CHECK(hn::ahead({ 0, 0 }, 0.0f, { 3.5f, -6.0f }, 1.0f, 12.0f, 1.8f) < 0.0f);      // the other lane
    CHECK(hn::ahead({ 0, 0 }, 0.0f, { 0.0f, 6.0f }, 1.0f, 12.0f, 1.5f) < 0.0f);       // behind
    CHECK(hn::ahead({ 0, 0 }, 1.5707963f, { 6.0f, 0.4f }, 1.0f, 12.0f, 1.5f) > 5.9f);
}

TEST_CASE("a horn's loop has no click, no offset, and sounds its two notes", "[horn][sound]") {
    using vibe::carhorn::Kind;
    for (Kind k : { Kind::Small, Kind::Large, Kind::Truck }) {
        const std::vector<int16_t> pcm = vibe::carhorn::make(k);
        REQUIRE(pcm.size() == size_t(vibe::carhorn::kSeconds * vibe::carhorn::kRate));
        int big = 0; double sum = 0.0, sq = 0.0;
        for (size_t i = 1; i < pcm.size(); ++i) { big = std::max(big, std::abs(int(pcm[i]) - int(pcm[i - 1]))); sum += pcm[i]; sq += double(pcm[i]) * pcm[i]; }
        CHECK(std::abs(int(pcm.front()) - int(pcm.back())) <= big);
        CHECK(std::abs(sum / double(pcm.size())) < 300.0);
        const double rms = std::sqrt(sq / double(pcm.size()));
        CHECK(rms > 3500.0);
        // (the energy at a note against a frequency between the notes: Goertzel over the whole loop)
        auto at = [&](double hz) { double re = 0, im = 0; for (size_t i = 0; i < pcm.size(); ++i) { const double w = 6.283185307179586 * hz * double(i) / vibe::carhorn::kRate; re += pcm[i] * std::cos(w); im += pcm[i] * std::sin(w); } return std::hypot(re, im) / double(pcm.size()); };
        const double low = k == Kind::Small ? 420.0 : k == Kind::Large ? 340.0 : 185.0;
        CHECK(at(low) > 20.0 * at(low + 37.0));
    }
}

TEST_CASE("a hard crash with a car left standing is looked at; a scrape, or a car that drives on, is not", "[horn][crowd]") {
    npc::CrashSites c;
    const glm::vec3 p(10.0f, 0.0f, 5.0f);
    auto stands = [&](glm::vec3, glm::vec3& at) { at = p + glm::vec3(2.0f, 0.0f, 0.0f); return true; };
    auto gone = [](glm::vec3, glm::vec3&) { return false; };
    c.blow(p, 4.0f); CHECK(c.sites.empty());
    c.blow(p, 15.0f); c.blow(p + glm::vec3(3.0f, 0.0f, 0.0f), 11.0f);
    REQUIRE(c.sites.size() == 1);
    for (int i = 0; i < 30; ++i) c.tick(0.5f, gone);
    CHECK(c.sites.empty());                                          // (he drove on)
    c.blow(p, 15.0f);
    for (int i = 0; i < 8; ++i) c.tick(0.5f, stands);
    REQUIRE(c.sites.size() == 1);
    CHECK(npc::CrashSites::seen(c.sites[0]));
    CHECK(c.sites[0].pos.x == p.x + 2.0f);
    for (int i = 0; i < 8; ++i) c.tick(0.5f, gone);
    CHECK(c.sites.empty());                                          // (towed away)
    // who comes and where they stand
    using namespace npc::crowd;
    CHECK(wreck_limit(2.0f, 5.0f) == 0);
    CHECK(wreck_limit(500.0f, 5.0f) == kWreckMax);
    for (uint32_t id : { 0x60000000u, 0x60000001u, 0x60000007u })
        for (int k = 0; k < kWreckTries; ++k) {
            const float r = glm::distance(wreck_slot(p, k, id), p);
            CHECK(r >= 5.5f); CHECK(r <= 12.8f);                     // (clear of the car)
            const uint8_t m = wreck_manner(k, id);
            CHECK((m == npc::kRingWatch || m == npc::kRingPhone));
            for (int j = 0; j < k; ++j) CHECK(glm::distance(wreck_slot(p, k, id), wreck_slot(p, j, id)) > 0.9f);
        }
}

// (hidden: writes the game's three horn files where it is run, assets/sounds/ - after a change of horn_synth.h)
TEST_CASE("write the horns' sound files", "[.hornfiles]") {
    using vibe::carhorn::Kind;
    for (Kind k : { Kind::Small, Kind::Large, Kind::Truck }) CHECK(vibe::siren::write_wav(vibe::carhorn::path(k), vibe::carhorn::make(k)));
}
