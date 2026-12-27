// The residents' goals and the people they are something to (npc/lives.h, npc/lives.cpp; 2026-12-26).
#include <catch2/catch_test_macros.hpp>
#include <array>
#include <cstdio>
#include <map>
#include <set>

#include "game/resident_dialog.h"
#include "npc/town.h"

using namespace vibe;
using namespace vibe::npc::town;

TEST_CASE("lives: a goal is worked at for days, reached or let go, and leaves something behind", "[lives]") {
    Aim a; Evening e;
    e.employed = e.worked = true; e.discipline = 0.8f;
    int cash = 60;
    a.goal = int(Goal::Save); a.since = 0;
    const Thing t = wish(5, a);
    int day = 1;
    Turn turn = Turn::On;
    for (; day < 40 && turn == Turn::On; ++day) { cash += 9; const int before = a.savings, purse = cash; turn = further(a, e, day, 5, cash); if (turn == Turn::On) CHECK(a.savings - before == purse - cash); }
    CHECK(turn == Turn::Reached);
    CHECK(day > 3);
    CHECK(a.has(t));
    CHECK(cash >= 30);                                  // (never his money for food)
    CHECK(wish(5, a) != t);
    a = {}; a.goal = int(Goal::Career);
    for (day = 1, turn = Turn::On; day < 60 && turn == Turn::On; ++day) turn = further(a, e, day, 5, cash);
    CHECK(turn == Turn::Reached); CHECK(a.rank == 1); CHECK(day > 5);
    a = {}; a.goal = int(Goal::Career); e.worked = false;
    for (day = 1, turn = Turn::On; day < 60 && turn == Turn::On; ++day) turn = further(a, e, day, 5, cash);
    CHECK(turn == Turn::Dropped); CHECK(a.rank == 0);
    a = {}; a.goal = int(Goal::MakeUp); e.row = true;
    CHECK(further(a, e, 2, 5, cash) == Turn::On);
    e.row = false;
    CHECK(further(a, e, 3, 5, cash) == Turn::Reached);
}

TEST_CASE("lives: two people have a story, the same from both sides, and it is not the same for everybody", "[lives]") {
    Population p;
    p.init(77, 4096, 6);
    int pairs = 0, steady = 0, never = 0, parted = 0;
    std::array<int, 9> seen{};
    for (int id = 0; id < p.stats.population; ++id) {
        const int o = p.hearts[size_t(id)];
        if (o < 0) continue;
        REQUIRE(p.hearts[size_t(o)] == id);
        CHECK(std::abs(p.community.age(id + 1, p.key(id)) - p.community.age(o + 1, p.key(o))) <= 8 + 7);
        if (o < id) continue;
        ++pairs;
        int couple = 0, ex = 0;
        for (int day = 20; day < 80; ++day) {
            const Kin k = p.kin(id, o, day);
            REQUIRE(p.kin(o, id, day) == k);
            ++seen[size_t(k)];
            couple += k == Kin::Partner; ex += k == Kin::Ex;
            if (day > 20 && k == Kin::Ex) CHECK(p.kin(id, o, day - 1) != Kin::Stranger);
        }
        steady += couple == 60; never += couple == 0; parted += ex > 0;
    }
    std::printf("[lives] %d pairs over 60 days: %d always a couple, %d never, %d parted at some time; days as strangers %d, dating %d, couple %d, bad patch %d, ex %d\n",
                pairs, steady, never, parted, seen[size_t(Kin::Stranger)], seen[size_t(Kin::Date)], seen[size_t(Kin::Partner)], seen[size_t(Kin::Strain)], seen[size_t(Kin::Ex)]);
    REQUIRE(pairs > 500);
    CHECK(steady > pairs / 50); CHECK(never > pairs / 20); CHECK(parted > pairs / 10); CHECK(parted < pairs / 2);
    for (Kin k : { Kin::Date, Kin::Partner, Kin::Strain, Kin::Ex }) CHECK(seen[size_t(k)] > pairs / 3);
}

TEST_CASE("lives: sixty days of a town", "[lives]") {
    Population p;
    p.init(31, 1300, 4);
    for (int day = 0; day < 60; ++day) for (int h : { 6, 9, 13, 17, 21, 23 }) { do p.advance(float(h), 0.9f); while (p.cursor); }
    std::map<int, int> goals;
    int reached = 0, dropped = 0, things = 0, masters = 0, rank = 0, broke = 0;
    for (int id = 0; id < p.stats.population; ++id) {
        const auto& h = p.history[size_t(id)];
        const auto& a = h.life.aim;
        ++goals[a.goal]; reached += a.reached; dropped += a.dropped; masters += a.master(); rank += a.rank;
        for (int t = 0; t < int(Thing::Count); ++t) things += a.has(Thing(t));
        broke += h.life.missed > 3;
        CHECK_FALSE(p.aim_words(id).empty());
        CHECK_FALSE(p.people_words(id).empty());
    }
    const float n = float(p.stats.population);
    std::printf("[lives] 60 days, %d people: %.1f goals reached and %.1f let go each, %.1f things, %d masters, mean rank %.1f, %d short of food; now:", p.stats.population, reached / n, dropped / n, things / n, masters, rank / n, broke);
    for (auto [g, k] : goals) std::printf(" %d:%d", g, k);
    std::printf("\n");
    CHECK(reached > p.stats.population * 2);
    CHECK(reached > dropped);
    CHECK(broke == 0);
    CHECK(goals.size() >= 6);
    for (auto [g, k] : goals) CHECK(k < p.stats.population / 2);
    // ... and it is all there again after a save; an old one is read too, its people begin anew
    Population q; q.init(31, 1300, 4);
    const auto bytes = p.encode();
    REQUIRE(q.restore(bytes));
    CHECK(q.encode() == bytes);
    for (int id = 0; id < 50; ++id) CHECK(q.aim_words(id) == p.aim_words(id));
}

TEST_CASE("lives: a couple moves in together, one who is left finds a place of his own, and a save keeps who lives where", "[lives][housing]") {
    auto housing = read_housing(VIBE_SOURCE_DIR "/levels/city/places/shoreside");
    REQUIRE(housing.beds() > 0);
    housing.shoreZone = 1;
    Population p;
    p.init(92, housing.target(), 2); p.housing = housing; p.tower = true;
    p.assign_homes({ 40, 41, 42 });
    const auto first = p.homes;
    const int n = p.stats.population;
    size_t most = 0; int parted = 0;
    std::set<int> were;                                                     // who shared a home a week ago
    for (int week = 1; week <= 26; ++week) {
        p.minute = week * 7 * 1440;
        for (int i = 0; i < n; ++i) p.settle(i, p.minute);
        std::vector<int> lives_there(p.tenants.size(), 0);
        std::set<int> now;
        for (int i = 0; i < n; ++i) {
            REQUIRE(p.homes[i] >= 0);
            ++lives_there[size_t(p.homes[i])];
            if (!p.shares(i)) continue;
            now.insert(i);
            CHECK(p.homes[i] == p.homes[p.hearts[i]]);
            CHECK(p.shares(p.hearts[i]));
        }
        REQUIRE(lives_there == p.tenants);
        for (size_t u = 0; u < lives_there.size(); ++u) REQUIRE(lives_there[u] <= p.beds(int(u)));
        for (int i : were) if (!now.count(i)) { ++parted; CHECK(p.homes[i] != p.homes[p.hearts[i]]); CHECK_FALSE(together(p.bond(i, p.minute / 1440 - 1))); }
        most = std::max(most, now.size()); were = now;
    }
    std::printf("[lives] %zu couples share a home, %d parted in half a year\n", most / 2, parted / 2);
    CHECK(most >= 40); CHECK(parted >= 2);
    // the commuters, the quarter's walkers and the families are where they were
    for (int i = 0; i < n; ++i)
        if ((i >= npc::kMaxAgents && i < npc::kMaxAgents + npc::kMaxCommuters) || i == 40 || i == 41 || i == 42 || p.parties[size_t(i % npc::kMaxAgents)].kind != Group::Solo) CHECK(p.homes[i] == first[i]);
    Population q;
    q.init(92, housing.target(), 2); q.housing = housing; q.tower = true;
    REQUIRE(q.restore(p.encode()));
    q.assign_homes({ 40, 41, 42 });
    CHECK(q.homes == p.homes); CHECK(q.tenants == p.tenants); CHECK(q.inside == p.inside);
    // and they say so
    int told = 0;
    for (int i : were) told += p.home_words(i).find("moved in with") != std::string::npos;
    CHECK(told * 5 >= int(were.size()) * 3);
}

TEST_CASE("lives: what somebody works at bends his free hours, never his work, meals or bed", "[lives]") {
    Population p;
    p.init(98, 1024, 4);
    p.observe(17.5f);
    int id = 0;
    while (id < 1024 && (p.employed(id, 0) || p.parties[size_t(id)].leader >= 0)) ++id;
    REQUIRE(id < 1024);
    auto& a = p.history[size_t(id)].life.aim;
    CHECK(p.day(id, 10, 1).intent == Intent::Hobby);
    a.goal = int(Goal::Company); CHECK(p.day(id, 10, 1).intent == Intent::Social);
    a.goal = int(Goal::Unwind);  CHECK(p.day(id, 10, 1).intent == Intent::Rest);
    a.goal = int(Goal::Fit);     CHECK(p.day(id, 10, 1).hobby == Hobby::Hiking);
    CHECK(p.day(id, 3, 1).intent == Intent::Sleep);
    p.history[size_t(id)].life.pantry = 0;
    CHECK(p.day(id, 10, 1).intent == Intent::Shop);
}

TEST_CASE("lives: asked about it, a resident tells", "[lives]") {
    Community social;
    auto c = social.describe(3, 1234u, 1, 2);
    c.aim = "I'm saving for a trip off the island."; c.people = "Nobody much, to be honest.";
    const auto d = game::dialog::resident_dialog(c);
    for (const auto& node : d.nodes) {
        REQUIRE(node.choices.size() <= game::dialog::kMaxChoices);
        for (const auto& choice : node.choices) REQUIRE(d.find(choice.next) >= 0);
    }
    REQUIRE(d.find("aim") >= 0); REQUIRE(d.find("people") >= 0);
    CHECK(d.nodes[size_t(d.find("aim"))].say == c.aim);
}

#include "npc/outings.h"

TEST_CASE("outings: few go out for themselves in the rush hours", "[lives][outings]") {
    CHECK(npc::outings::most_out(8.0f) < npc::outings::most_out(11.0f) / 3);
    CHECK(npc::outings::most_out(17.0f) < npc::outings::most_out(18.5f) / 3);
}

TEST_CASE("outings: some drive out in their free hours, nobody from his work or his bed, and not to a closed door", "[lives][outings]") {
    Population p;
    p.init(98, 900, 4);
    std::array<int, 24> by_hour{};
    std::array<int, 4> to{};
    int days = 0;
    std::set<int> out_ever;
    for (int day = 1; day < 8; ++day) for (int h = 0; h < 24; ++h) {
        p.minute = day * 1440 + h * 60;
        days = day;
        for (int id = 0; id < p.stats.population; ++id) {
            const int w = npc::outings::wish(p, id, float(h), 1.0f, 0);
            CHECK(w == npc::outings::wish(p, id, float(h), 1.0f, 0));
            if (w < 0) continue;
            CHECK(w != 0);                                         // (never to where he lives or works)
            CHECK(npc::outings::open(w, float(h)));
            CHECK_FALSE(p.on_duty(id, day, float(h)));
            ++by_hour[size_t(h)]; ++to[size_t(w)]; out_ever.insert(id);
        }
    }
    int all = 0; for (int n : by_hour) all += n;
    std::printf("[outings] %.2f wishes per head and day; to the shops %d, the circuit %d; at 3h %d, 11h %d, 15h %d, 18h %d, 21h %d\n",
                float(all) / float(p.stats.population * days), to[1], to[3], by_hour[3], by_hour[11], by_hour[15], by_hour[18], by_hour[21]);
    CHECK(by_hour[3] == 0);
    CHECK(to[1] > 0); CHECK(to[3] > 0); CHECK(to[2] == 0);
    CHECK(int(out_ever.size()) > p.stats.population / 2);
    CHECK(all < p.stats.population * days * 5);
}

#include "npc/unease.h"

TEST_CASE("outings: who has no car takes the bus to where his day is - home at night, to his work, to the shops - and rides on in between", "[lives][outings]") {
    Population p;
    p.init(5, 3000, 2);
    for (int id = 0; id < 400; id += 3) p.history[size_t(id)].life.pantry = 0;
    p.minute = 3 * 1440;
    constexpr int kPlaces = 6, kShops = 2;
    std::map<int, int> night, noon;
    int to_shops = 0, shopping = 0, at_work = 0, working = 0;
    for (int id = 0; id < 400; ++id) {
        const int home = npc::outings::stop_of(p, id, true, kPlaces, kShops), work = npc::outings::stop_of(p, id, false, kPlaces, kShops);
        REQUIRE(home >= 0); REQUIRE(home < kPlaces); REQUIRE(work >= 0); REQUIRE(work < kPlaces);
        CHECK(home != work); CHECK(home != kShops);
        p.minute = 3 * 1440 + 120;
        if (p.day(id, 2.0f, 1.0f).sleeping) CHECK(npc::outings::ride_to(p, id, 2.0f, 1.0f, kPlaces, kShops) == home);
        for (float h = 7.0f; h < 21.0f; h += 0.5f) {
            p.minute = 3 * 1440 + int(h * 60.0f);
            const int to = npc::outings::ride_to(p, id, h, 1.0f, kPlaces, kShops);
            REQUIRE(to >= 0); REQUIRE(to < kPlaces);
            const auto day = p.day(id, h, 1.0f);
            if (day.intent == Intent::Shop && npc::outings::open(npc::outings::Shops, h)) { ++shopping; to_shops += to == kShops; }
            if (day.intent == Intent::Work) { ++working; at_work += to == work; }
            CHECK(to == npc::outings::ride_to(p, id, h, 1.0f, kPlaces, kShops));
        }
    }
    CHECK(shopping > 0); CHECK(to_shops == shopping);
    CHECK(working > 0); CHECK(at_work == working);
}

TEST_CASE("unease: a gun aimed at him, a gun carried, somebody behind him all the time", "[lives][unease]") {
    using namespace vibe::npc::unease;
    using vibe::npc::Presence;
    int asked = 0;
    auto open = [&] { ++asked; return true; };
    auto wall = [&] { return false; };
    Person a; a.pos = { 0, 0, 0 }; a.yaw = 0.0f; a.courage = 0.2f;           // (he looks along -z)
    Presence p; p.gun = p.aiming = true; p.pos = { 0, 0, -15 }; p.dir = { 0, 1 }; p.pitch = -0.035f;
    auto first = [&](const Presence& q, const Person& who, float secs, auto&& clear, float* when = nullptr) {
        State s;
        for (float t = 0.0f; t < secs; t += 0.2f) if (const Do d = step(s, q, who, 0.2f, clear); d != Do::Nothing) { if (when) *when = t; return d; }
        return Do::Nothing;
    };
    float at = 0.0f;
    CHECK(first(p, a, 5, open, &at) == Do::Run); CHECK(at < 1.0f);
    CHECK(first(p, a, 5, wall) == Do::Nothing);                    // (behind a wall)
    p.pos.z = -5; p.pitch = -0.1f; CHECK(first(p, a, 5, open) == Do::Cower);
    a.courage = 0.9f; CHECK(first(p, a, 5, open) == Do::Run);
    p.dir = { 0.5f, 0.866f }; p.aiming = true;
    CHECK(first(p, a, 3, open) == Do::Nothing);                    // (aimed past him)
    p.dir = { 0, 1 }; a.yaw = 3.14159f; p.pos.z = -15;
    CHECK(first(p, a, 5, open) == Do::Nothing);                    // (behind his back: he does not know)

    // carried: a look, then only the timid walk off
    p.aiming = false; a.yaw = 0.0f; p.pos.z = -6; p.vel = { 0.8f, 0 };
    for (float courage : { 0.2f, 0.9f }) {
        a.courage = courage;
        State s; int looks = 0, leaves = 0, other = 0;
        for (float t = 0; t < 40; t += 0.2f) switch (step(s, p, a, 0.2f, open)) {
            case Do::Look: ++looks; break; case Do::Leave: ++leaves; break; case Do::Nothing: break; default: ++other; }
        CHECK(looks == 1); CHECK(leaves == (courage < 0.4f)); CHECK(other == 0);
    }
    p.pos.z = -2; p.vel = { 0, 0 }; a.courage = 0.2f;
    CHECK(first(p, a, 40, open) == Do::Nothing);                   // (he comes to talk)
    p.gun = false; p.pos.z = -6; p.vel = { 0.8f, 0 };
    CHECK(first(p, a, 40, open) == Do::Nothing);

    // followed: asks, then leaves; somebody who only goes the same way for a moment is no follower
    a.walking = true; a.speed = 1.4f; p.pos = { 0, 0, 4 }; p.vel = { 0, -1.4f }; p.dir = { 0, -1 };
    State s; std::vector<Do> did; std::vector<float> when;
    for (float t = 0; t < 60; t += 0.2f) if (const Do d = step(s, p, a, 0.2f, open); d != Do::Nothing) { did.push_back(d); when.push_back(t); }
    REQUIRE(did.size() >= 2);
    CHECK(did[0] == Do::Ask); CHECK(did[1] == Do::Leave);
    CHECK(when[0] > 10.0f); CHECK(when[1] - when[0] > 5.0f);
    CHECK(first(p, a, 12, open) == Do::Nothing);
    asked = 0; p.pos = { 0, 0, 60 };
    CHECK(first(p, a, 20, open) == Do::Nothing); CHECK(asked == 0);  // (far off: not even a line of sight is asked for)
}
