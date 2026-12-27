// THE CLUB'S PEOPLE (engine/party_floor.h, party_dj.h): groups that stand together and do not stand in each other, everybody
// something of his own, hands up only at a drop, room for the player; and a DJ whose hands are on what moves.
#include "engine/party_dj.h"
#include "engine/party_floor.h"
#include "engine/party_hands.h"

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <set>
#include <sstream>

using namespace vibe;

static party::Rig rig() {
    for (const char* p : { "levels/city/places/afterglow/afterglow.rig", "../levels/city/places/afterglow/afterglow.rig", "../../levels/city/places/afterglow/afterglow.rig" }) {
        std::ifstream f(p, std::ios::binary); if (!f) continue;
        std::stringstream s; s << f.rdbuf(); return party::parse(s.str());
    }
    return {};
}

TEST_CASE("the dance floor: groups, apart from each other", "[party][floor]") {
    const party::Rig r = rig(); REQUIRE(r.cast.size() > 100);
    const party::Floor f = party::Floor::make(r);
    REQUIRE(f.body.size() >= 30);
    int alone = 0, big = 0;
    for (const auto& g : f.groups) { alone += g.n == 1; big += g.n >= 3; }
    CHECK(alone <= 4); CHECK(big >= 5);
    for (size_t a = 0; a < f.groups.size(); ++a)
        for (size_t b = a + 1; b < f.groups.size(); ++b)
            CHECK(glm::distance(f.groups[a].at, f.groups[b].at) > party::Floor::ring(f.groups[a].n) + party::Floor::ring(f.groups[b].n) + 0.40f);
}

TEST_CASE("the dance floor lives: nobody in anybody, people walk, turn and face each other", "[party][floor]") {
    party::Floor f = party::Floor::make(rig()); REQUIRE(!f.body.empty());
    f.bar_lo = { -5.4f, -39.0f }; f.bar_hi = { -5.1f, -28.0f };
    double beats = 100.0; const float dt = 1.0f / 60.0f; f.place(beats, party::Energy::Groove);
    int walked = 0, close = 0, frames = 0, facing = 0, asked = 0, tight = 0; std::set<int> walkers; double most = 0.0; std::vector<float> turned(f.body.size(), 0.0f);
    for (int k = 0; k < 60 * 90; ++k) {
        const auto was = f.body; f.step(beats, dt, party::Energy::High, glm::vec3(0.0f), false); beats += dt * 126.0 / 60.0;
        for (size_t i = 0; i < f.body.size(); ++i) {
            most = std::max(most, double(glm::distance(was[i].at, f.body[i].at) / dt));
            turned[i] += std::abs(party::wrap(f.body[i].yaw - was[i].yaw)) + std::abs(f.body[i].goal.spin - was[i].goal.spin);
            if (f.body[i].walks) { ++walked; walkers.insert(int(i)); }
        }
        if (k % 30 || k < 300) continue;
        for (size_t i = 0; i < f.body.size(); ++i) {
            for (size_t j = i + 1; j < f.body.size(); ++j) { ++frames; close += glm::distance(f.body[i].at, f.body[j].at) < 0.44f; tight += !f.body[i].walks && !f.body[j].walks && glm::distance(f.body[i].at, f.body[j].at) < 0.62f; }
            const auto& b = f.body[i]; const auto& G = f.groups[size_t(b.group)];
            if (G.n > 1 && !b.walks && b.goal.look >= 0 && b.goal.doing == party::Doing::Dance) { ++asked; facing += std::abs(party::wrap(party::yaw_to(f.body[size_t(b.goal.look)].at - b.at) - b.yaw)) < 1.75f; }      // (within what a neck can turn)
        }
    }
    CHECK(most < 3.5);                                        // no jump
    CHECK(double(close) / frames < 0.0015);                   // (a brush in passing, no two in one place)
    CHECK(double(tight) / frames < 0.0015);                   // (two who dance keep an arm's length)
    CHECK(walkers.size() > f.body.size() / 4); CHECK(double(walked) / (60.0 * 90 * double(f.body.size())) < 0.25);
    CHECK(double(facing) / asked > 0.75);
    int still = 0; for (float t : turned) still += t < 3.0f;
    CHECK(still == 0);
}

TEST_CASE("the player is let through and joined", "[party][floor]") {
    party::Floor f = party::Floor::make(rig()); double beats = 40.0; f.place(beats, party::Energy::Groove);
    const glm::vec2 me = f.groups[0].at;
    for (int k = 0; k < 400; ++k) { f.step(beats, 1.0f / 60.0f, party::Energy::Groove, glm::vec3(me, 0.75f), true); beats += 0.035; }
    int turned = 0, near_by = 0;
    for (const auto& b : f.body) {
        const float d = glm::distance(b.at, me); CHECK(d > 0.45f);
        if (d < 1.8f) { ++near_by; turned += std::abs(party::wrap(party::yaw_to(me - b.at) - b.yaw)) < 1.0f; }
    }
    CHECK(near_by > 0); CHECK(turned == near_by);
}

TEST_CASE("nobody walks on the spot against something, nobody leaves the room", "[party][floor]") {
    party::Floor f = party::Floor::make(rig()); REQUIRE(!f.body.empty());
    f.bar_lo = { -5.45f, -36.9f }; f.bar_hi = { -5.15f, -27.8f }; f.room_lo = { -5.6f, -41.6f }; f.room_hi = { 11.6f, -26.6f };
    for (const glm::vec2 c : { glm::vec2(-2.6f, -27.0f), glm::vec2(10.6f, -27.0f), glm::vec2(-2.6f, -40.2f), glm::vec2(10.6f, -40.2f) }) f.block.push_back(glm::vec3(c, 0.62f));
    double beats = 60.0; const float dt = 1.0f / 60.0f; f.place(beats, party::Energy::Groove); std::vector<float> on_spot(f.body.size(), 0.0f); float worst = 0.0f;
    for (int k = 0; k < 60 * 180; ++k) {
        f.step(beats, dt, party::Energy::Groove, glm::vec3(0.0f), false); beats += dt * 132.0 / 60.0;
        for (size_t i = 0; i < f.body.size(); ++i) {
            const auto& b = f.body[i]; on_spot[i] = b.walks && b.go < 0.18f ? on_spot[i] + dt : 0.0f; worst = std::max(worst, on_spot[i]);
            CHECK(b.at.x >= f.room_lo.x); CHECK(b.at.x <= f.room_hi.x); CHECK(b.at.y >= f.room_lo.y); CHECK(b.at.y <= f.room_hi.y);
        }
    }
    CHECK(worst < 0.7f);
}

TEST_CASE("the DJ's head: down on the kick, never the same for long, never out of a neck's reach", "[party][dj]") {
    using namespace party::dj; std::set<int> deep, gaze; float most = 0.0f; float was = head_nod(0.0, false);
    Desk d;
    for (double b = 0.0; b < 512.0; b += 0.02) {
        const float n = head_nod(b, false); CHECK(std::abs(n - was) < 0.09f); was = n; most = std::max(most, std::abs(n));
        const Now w = now(b, false, d); gaze.insert(w.gaze); CHECK(std::abs(w.tilt) < 0.36f); CHECK(w.look.z < 0.0f);
        if (b - std::floor(b) < 0.02 && int(b) % 8 == 4) deep.insert(int(n * 60.0f));
    }
    CHECK(most < 0.4f); CHECK(deep.size() >= 5); CHECK(gaze.size() > 30);
}

TEST_CASE("the moves: many at once, hands up only at a drop", "[party][floor]") {
    for (int b = 0; b < 640; b += 8) {
        std::set<int> now; int hands = 0;
        for (uint32_t w = 0; w < 34; ++w) {
            const int m = party::move_of(w + 100u, b, party::Energy::High); now.insert(m);
            CHECK(party::kMoves[m].kind != party::Kind::Hands);
            hands += party::kMoves[party::move_of(w + 100u, b, party::Energy::Drop)].kind == party::Kind::Hands;
            const float s = party::move_share(m, w, b + 0.3), v = party::pack_move(m, w % 2, s);
            CHECK(party::packed_move(v) == m); CHECK(party::packed_mirror(v) == bool(w % 2)); CHECK(std::abs(party::packed_share(v) - s) < 0.002f);
        }
        CHECK(now.size() >= 7); CHECK(hands <= 22);
        int tech = 0, up = 0; std::set<int> late;
        for (uint32_t w = 0; w < 34; ++w) {
            const auto kind = party::kMoves[party::move_of(w + 100u, b, party::Energy::High, true)].kind; tech += kind == party::Kind::Techno || kind == party::Kind::Trance; late.insert(party::move_of(w + 100u, b, party::Energy::High, true));
            up += party::kMoves[party::move_of(w + 100u, b, party::Energy::Drop, true)].kind == party::Kind::Jump;
        }
        CHECK(tech >= 28); CHECK(late.size() >= 7); CHECK(up <= 24);
    }
}

TEST_CASE("the DJ: a hand on every control that moves, in reach, without a jump", "[party][dj]") {
    using namespace party::dj;
    Desk d; double beats = 0.0; const float dt = 1.0f / 60.0f; Now was = now(beats, false, d); std::set<int> jobs; int moved = 0, scratched = 0;
    for (int k = 0; k < 60 * 180; ++k) {
        const Desk o = d; step(d, beats, dt, false); beats += dt * 126.0 / 60.0; const Now n = now(beats, false, d);
        for (int h = 0; h < 2; ++h) {
            jobs.insert(n.job[h]); const glm::vec3 g = n.hand[h].grip, shoulder((h ? 0.19f : -0.19f), 1.43f, -0.04f);
            CHECK(glm::distance(g, was.hand[h].grip) / dt < 3.2f); CHECK(glm::distance(g, shoulder) < (n.hand[h].grasp ? 0.74f : 0.70f));
        }
        const auto held = [&](glm::vec3 at) { return std::min(glm::distance(n.hand[0].grip, at), glm::distance(n.hand[1].grip, at)) < 0.13f; };
        for (int i = 0; i < kKnobs; ++i) if (std::abs(d.knob[i] - o.knob[i]) > 1e-4f) { ++moved; CHECK(held(knob_at(i))); }
        for (int i = 0; i < kFaders; ++i) if (std::abs(d.fader[i] - o.fader[i]) > 1e-4f) { ++moved; CHECK(held(fader_at(i, d.fader[i]))); }
        for (int i = 0; i < 2; ++i) {      // (a record that does not run at its own speed has fingers on it, or is just let go)
            const glm::vec3 c = deck_at(i); const float r = glm::length(glm::vec2(n.hand[i].grip.x - c.x, n.hand[i].grip.z - c.z));
            if (d.speed[i] > 0.05f) { ++scratched; CHECK(r < kRecordR); CHECK(std::abs(n.hand[i].grip.y - c.y) < 0.04f); CHECK(n.hand[i].grasp == kTips); }
        }
        was = n;
    }
    CHECK(scratched > 100); CHECK(moved > 1500); CHECK(jobs.size() >= 6);
}

TEST_CASE("the DJ's hands: open on the way, closed on the thing, a control worked on the beat", "[party][dj][hands]") {
    using namespace party::dj; Desk d; double beats = 0.0; const float dt = 1.0f / 60.0f; Now was = now(0.0, false, d); float far_turn = 0.0f, fastest = 0.0f; int opened = 0;
    for (int k = 0; k < 60 * 180; ++k) {
        step(d, beats, dt, false); beats += dt * 126.0 / 60.0; const Now n = now(beats, false, d);
        for (int h = 0; h < 2; ++h) {
            const Hand& a = n.hand[h]; const double c = hand_clock(h, beats); const float in = float(c - kJob * std::floor(c / kJob));
            if (in > 1.4f && in < 7.4f) CHECK(a.open == 0.0f);
            opened += a.open > 0.9f;
            CHECK(std::abs(a.open - was.hand[h].open) < 0.16f);
            if (n.job[h] == int(Job::Knob) && in > 1.5f && in < 7.0f) far_turn = std::max(far_turn, std::abs(std::atan2(a.fingers.x, -a.fingers.z)));
            const float turned = std::acos(std::clamp(glm::dot(a.fingers, was.hand[h].fingers), -1.0f, 1.0f)) / dt; fastest = std::max(fastest, turned);
        }
        was = n;
    }
    CHECK(opened > 500); CHECK(far_turn > 0.5f); CHECK(fastest < 13.0f);
}

TEST_CASE("the dancers' hands: alive on the beat, no two alike, no jump, no finger bent backwards", "[party][hands]") {
    using namespace party; const float dt = 1.0f / 60.0f;
    for (Kind kind : { Kind::Calm, Kind::Groove, Kind::Hard, Kind::Hands, Kind::Spin, Kind::Clap, Kind::Drink, Kind::Trance, Kind::Techno, Kind::Jump }) {
        std::set<int> seen; float least = 1e9f;
        for (uint32_t who = 5000; who < 5012; ++who) for (int side = 0; side < 2; ++side) {
            hands::Hand was = hands::dancing(who, side, kind, 100.0); float lo = 1e9f, hi = -1e9f;
            for (double b = 100.0; b < 140.0; b += dt * 126.0 / 60.0) {
                const hands::Hand h = hands::dancing(who, side, kind, b);
                for (int f = 0; f < 4; ++f) for (int j = 0; j < 3; ++j) { CHECK(h.pose.curl[f][j] > -0.12f); CHECK(h.pose.curl[f][j] < 1.65f); CHECK(std::abs(h.pose.curl[f][j] - was.pose.curl[f][j]) < 0.40f); }
                CHECK(std::abs(h.flex) < 0.45f); CHECK(std::abs(h.flex - was.flex) < 0.24f);
                lo = std::min(lo, h.pose.curl[1][1]); hi = std::max(hi, h.pose.curl[1][1]); was = h;
            }
            least = std::min(least, hi - lo); seen.insert(int(40.0f * hands::dancing(who, side, kind, 120.3).pose.curl[1][0]));
        }
        CHECK(least > (kind == Kind::Clap ? 0.03f : 0.12f)); CHECK(seen.size() >= 4);
    }
}
