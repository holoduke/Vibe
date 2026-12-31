// [party] engine/party_centre.h: the rig, the hours, the pins, the score, the throw.
#include "engine/party_bowler.h"
#include "engine/party_centre.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

using namespace vibe;

static party::Rig rig() {
    std::ifstream f("levels/city/places/afterglow/afterglow.rig"); std::stringstream s; s << f.rdbuf();
    return party::parse(s.str());
}

TEST_CASE("the party centre's rig is all there", "[party]") {
    const auto r = rig();
    REQUIRE(r.lanes.size() == 12); REQUIRE(r.cast.size() > 180); REQUIRE(r.cast.size() <= 288);
    REQUIRE(r.heads.size() >= 6); REQUIRE(r.ball.w > 0.3f); REQUIRE(r.speakers.size() >= 4); REQUIRE(r.fires.size() == 3);
    int club = 0, top = 0, hall = 0;
    for (const auto& c : r.cast) { club += c.zone == party::Zone::Club; top += c.zone == party::Zone::Top; hall += c.zone == party::Zone::Hall; }
    REQUIRE(club > 50); REQUIRE(top > 60); REQUIRE(hall > 40);
}

TEST_CASE("the mirror balls over the club's way in hang clear of everybody's head", "[party]") {
    // the treads as tools/party/party_shell.py stair() lays them: 33 risers, a landing of 1.3 m half way (z from -18.4 down to -28.8), then the lobby's floor
    const auto floor_at = [](float z) {
        const float d = -z - 18.4f, run = (10.4f - 1.3f) / 32.0f, rise = 5.7f / 33.0f; if (d <= 0.0f) return 0.30f;
        float y = 0.0f; for (int i = 1; i < 33; ++i) { y += i == 16 ? run + 1.3f : run; if (d < y) return 0.30f - rise * float(i); } return -5.40f; };
    float least = 1e9f; size_t corners = 0;
    for (const char* part : { "", ".2" }) {
        std::ifstream f(std::string("levels/city/places/afterglow/afterglow_balls") + part + ".mesh", std::ios::binary); REQUIRE(f.good());
        std::string line; while (std::getline(f, line)) {
            if (line.empty() || (line[0] != '-' && (line[0] < '0' || line[0] > '9'))) continue;
            char* e = nullptr; std::strtof(line.c_str(), &e); const float y = std::strtof(e, &e), z = std::strtof(e, &e); least = std::min(least, y - floor_at(z)); ++corners; }
    }
    REQUIRE(corners > 300000); CAPTURE(least); REQUIRE(least > 2.3f);
    // the great ball is a thing the game turns: its place in the code is the generator's
    std::ifstream py("tools/party/party_balls.py"), cpp("levels/city/code/party_centre.cpp"); std::stringstream a, b; a << py.rdbuf(); b << cpp.rdbuf();
    REQUIRE(a.str().find("LOBBY_BALL = (24.0, 36.2, CH - 1.42, .64)") != std::string::npos); REQUIRE(b.str().find("kLobbyBall{ 24.0f, -2.04f, -36.2f }") != std::string::npos); REQUIRE(b.str().find("kLobbyBallR = 0.64f") != std::string::npos);
}

TEST_CASE("the club opens at night, the lanes by day", "[party]") {
    REQUIRE(!party::club_open(12.0f)); REQUIRE(party::club_open(23.0f)); REQUIRE(party::club_open(3.0f)); REQUIRE(!party::club_open(4.5f));
    REQUIRE(party::hall_open(12.0f)); REQUIRE(party::hall_open(1.0f)); REQUIRE(!party::hall_open(8.0f));
    const auto r = rig();
    auto here = [&](float h, party::Zone z) { int n = 0; for (int i = 0; i < int(r.cast.size()); ++i) n += r.cast[size_t(i)].zone == z && party::there(r.cast[size_t(i)], i, h); return n; };
    REQUIRE(here(12.0f, party::Zone::Club) == 0); REQUIRE(here(23.5f, party::Zone::Club) > 45);
    REQUIRE(here(8.0f, party::Zone::Hall) == 0); REQUIRE(here(13.0f, party::Zone::Hall) < here(21.0f, party::Zone::Hall));
    int doors = 0; for (int i = 0; i < int(r.cast.size()); ++i) if (r.cast[size_t(i)].role == party::Role::Bouncer) { doors += party::there(r.cast[size_t(i)], i, 21.0f); REQUIRE(!party::there(r.cast[size_t(i)], i, 15.0f)); }
    REQUIRE(doors == 2);
}

TEST_CASE("pins fall as they should", "[party]") {
    REQUIRE(party::count(party::fall(0x3FFu, { 0.62f, 0.0f, 7.5f })) == 10);                 // the gutter
    REQUIRE(party::fall(0x3FFu, { 0.06f, -0.05f, 7.6f }) == party::fall(0x3FFu, { 0.06f, -0.05f, 7.6f }));
    int strikes = 0, sum = 0, n = 0;
    for (int i = 0; i < 40; ++i) { const int d = 10 - party::count(party::fall(0x3FFu, { 0.03f + 0.002f * float(i), -0.05f, 7.6f })); strikes += d == 10; REQUIRE(d >= 5); }
    REQUIRE(strikes >= 6);                                                                     // the pocket
    for (float x = -0.5f; x <= 0.5f; x += 0.02f) { sum += 10 - party::count(party::fall(0x3FFu, { x, -0.03f, 7.6f })); ++n; }
    REQUIRE(sum / n >= 4); REQUIRE(sum / n <= 9);
    const uint32_t ten = 1u << 9;
    REQUIRE(party::fall(ten, { 0.457f, 0.0f, 7.0f }) == 0u); REQUIRE(party::fall(ten, { -0.3f, 0.0f, 7.0f }) == ten);
    REQUIRE(party::fall(1u, { 0.10f, 0.0f, 7.0f }) == 0u);
}

TEST_CASE("a game is counted by the rules", "[party]") {
    party::Score p; for (int i = 0; i < 12; ++i) p.add(10); REQUIRE(p.total() == 300); REQUIRE(p.over());
    party::Score s; for (int i = 0; i < 21; ++i) s.add(5); REQUIRE(s.total() == 150); REQUIRE(s.over());
    party::Score o; for (int i = 0; i < 20; ++i) o.add(i % 2 ? 1 : 8); REQUIRE(o.total() == 90); REQUIRE(o.over());
    party::Score q; q.add(7); REQUIRE(q.now().left == 3); q.add(3); REQUIRE(q.now().frame == 1); q.add(4); REQUIRE(q.total() == 18);
}

TEST_CASE("a lane's clock, its machine and the throw go together", "[party]") {
    int strikes = 0, spares = 0, all = 0;
    for (int lane = 0; lane < 12; ++lane) {
        party::Lane l;
        for (double c = 0.0; c < 38.0 * 12; c += 19.0) {
            const auto r = party::roll_at(lane, c); REQUIRE(r.t >= 0.0f); REQUIRE(r.t < party::kBall);
            l.follow(r); REQUIRE((l.after & ~l.before) == 0u);
            if (r.ball == 0) { ++all; strikes += l.after == 0; } else spares += l.before != 0 && l.after == 0;
        }
    }
    REQUIRE(strikes > 0); REQUIRE(strikes < all / 2); REQUIRE(spares > 0);
    REQUIRE(party::kReady < party::kBall);
    REQUIRE(party::machine_at(0.0f).lift == 0.0f); REQUIRE(party::machine_at(party::kBall).down == 0.0f);
    REQUIRE(party::swing(0.0f).hand.y < 0.45f);                                                // low at the release ...
    for (float t = -3.3f; t < 1.2f; t += 0.02f) REQUIRE(glm::distance(party::swing(t).hand, party::swing(t + 0.02f).hand) < 0.11f);      // ... and never a jump
    const party::Shot sh{ 0.1f, -0.04f, 7.5f };
    REQUIRE(party::ball_x(sh, 0.3f, 0.0f) == Catch::Approx(0.3f)); REQUIRE(party::ball_x(sh, 0.3f, 1.0f) == Catch::Approx(0.1f));
}

TEST_CASE("a bowler takes the ball, runs up, throws and walks back without a jump", "[party]") {
    using Does = party::Bowler::Does; const glm::vec2 went(0.0f, 2.88f);
    for (int lane = 0; lane < 2; ++lane) {
        // a strike, the turn without a ball, a ball that leaves some, the one after them
        struct Turn { bool idle, more; }; const Turn turns[] = { { false, false }, { true, true }, { false, true }, { false, true } };
        party::Bowler last = party::bowler_at(party::kBall - 1e-3f, lane, false, true, went); bool ball = true;
        for (const Turn& q : turns) {
            int seen = 0;
            for (float t = 0.0f; t < party::kBall; t += 0.01f) {
                const party::Bowler b = party::bowler_at(t, lane, q.idle, q.more, went); seen |= 1 << int(b.does);
                glm::vec2 at = b.at, was = last.at;      // (in the throw he goes with the clip: `went` at its end)
                if (last.does == Does::Throw && b.does != Does::Throw) was += glm::vec2(went.x, -went.y);
                REQUIRE(glm::distance(at, was) < 0.02f); REQUIRE(std::abs(b.yaw - last.yaw) < 0.10f);
                const bool holds = b.does == Does::Hold || b.does == Does::Throw || b.does == Does::Carry || b.does == Does::Take;
                if (b.does == Does::Hold || b.does == Does::Carry) REQUIRE(ball);
                if (b.does == Does::Take) ball = true;
                if (!holds) ball = false;
                last = b;
            }
            REQUIRE(((seen >> int(Does::Throw)) & 1) == (q.idle ? 0 : 1)); REQUIRE(((seen >> int(Does::Take)) & 1) == (q.more ? 1 : 0));
        }
        const glm::vec3 r = party::returned(lane), start = party::returned(lane, party::kReturnAt);
        REQUIRE(std::abs(r.x) < party::kReturnX); REQUIRE(start.z > r.z);
        REQUIRE(party::kRunUp + party::kBehind - went.y - 0.2f > 0.02f);      // the shoe stops behind the line
    }
}

TEST_CASE("who works the bar goes his round without a jump", "[party]") {
    bool did[6] = {};
    party::Barman was = party::barman_at(0.0);
    for (double t = 0.0; t < 70.0; t += 1.0 / 60.0) {
        const party::Barman b = party::barman_at(t);
        did[int(b.doing)] = true;
        REQUIRE(std::abs(b.along) <= party::kBarHalf + 1e-4f);
        REQUIRE(std::abs(b.along - was.along) < 0.04f);
        REQUIRE(std::abs(std::remainder(b.turn - was.turn, 6.2831853f)) < 0.12f);
        if (b.doing == party::Bar::Shake || b.doing == party::Bar::Draw || b.doing == party::Bar::Serve) REQUIRE(std::cos(b.turn) > 0.99f);      // (at the counter: his face to the guests)
        was = b;
    }
    for (bool d : did) REQUIRE(d);
    const auto r = rig(); int bar = 0, sat = 0, fresh = 0;
    for (const auto& c : r.cast) {
        bar += c.role == party::Role::Shake && c.zone == party::Zone::Club; fresh += c.role == party::Role::Fresh;
        sat += c.role == party::Role::Dine && c.zone == party::Zone::Club && std::abs(c.at.x + 6.28f) < 0.2f;
    }
    REQUIRE(bar == 5); REQUIRE(sat >= 9); REQUIRE(fresh == 4);
    // the toilets: two behind the ladies' door (x 19.3 - 20.4), two behind the gents' (27.6 - 28.7)
    int women = 0; for (const auto& c : r.cast) if (c.role == party::Role::Fresh) { women += party::ladies(c); CHECK((c.at.x < 22.4f || c.at.x > 26.0f)); }
    CHECK(women == 2);
}
