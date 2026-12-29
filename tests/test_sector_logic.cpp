// What happens in a place: engine/sector_logic.h.
#include "engine/sector_logic.h"
#include "engine/gallery_damage.h"
#include "engine/resource.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>

using namespace vibe;
namespace sl = vibe::sector_logic;

namespace {
sl::Place place(const char* rules) {
    auto p = std::make_shared<sl::Program>();
    std::string err;
    INFO(rules);
    const bool ok = sl::parse(std::string("vibe-logic 1\n") + rules, *p, &err);
    INFO(err);
    REQUIRE(ok);
    return sl::Place(p);
}
std::string why(const std::string& rules) { sl::Program p; std::string e; return sl::parse("vibe-logic 1\n" + rules, p, &e) ? "" : e; }
struct Run {
    sl::Place P; sl::Now now; std::vector<sl::Request> out;
    explicit Run(const char* r) : P(place(r)) {}
    size_t go(double dt = 0.0, size_t steps = 2000) { now.t += dt; return P.tick(now, steps, out); }
    std::string said() { std::string s; for (const auto& q : out) if (q.what == sl::Ask::Say) s += (s.empty() ? "" : "|") + q.words; out.clear(); return s; }
};
}  // namespace

TEST_CASE("logic: a rule waits for its event, reckons, and asks", "[sector][logic]") {
    Run r("area yard disc 10 0 5\nkeep best = 3\non enter yard by player\n  set n = n + 1\n  if n > 1 and best >= 3\n    say \"visit {n} of {best}\" 4\n  elseif n = 1\n    say \"first\"\n  else\n    say \"never\"\n  end\non leave yard\n  say \"bye\"\n");
    const sl::Seen far{ 1, { 0, 0, 0 } }, in{ 1, { 11, 0, 1 } }, edge{ 1, { 15.2f, 0, 0 } };
    r.P.look(sl::Who::Player, &far, 1); r.go(); CHECK(r.said() == "");
    r.P.look(sl::Who::Player, &in, 1); r.go(); CHECK(r.said() == "first");
    r.P.look(sl::Who::Player, &edge, 1); r.go(); CHECK(r.said() == "");      // (on the line: still inside)
    r.P.look(sl::Who::Player, &far, 1); r.go(); CHECK(r.said() == "bye");
    r.P.look(sl::Who::Player, &in, 1); r.go(); CHECK(r.said() == "visit 2 of 3");
    r.P.look(sl::Who::Car, &in, 1); r.go(); CHECK(r.said() == "");           // (nobody asked about cars)
}

TEST_CASE("logic: waits, beats, loops and the clock", "[sector][logic]") {
    Run r("on start\n  repeat 3\n    set k = k + 1\n    say \"{k}\"\n    wait 1\n  end\n  while k < 5\n    set k = k + 1\n  end\n  say \"done {k}\"\non every 10\n  say \"beat\"\non hour 18\n  say \"six\"\non evening\n  say \"dark\"\non message ring\n  say \"ring {v}\"\n  set v = value\n");
    r.go(); CHECK(r.said() == "1");
    r.go(0.5); CHECK(r.said() == "");
    r.go(0.6); CHECK(r.said() == "2");
    r.go(1.1); CHECK(r.said() == "3");
    r.go(1.1); CHECK(r.said() == "done 5");
    r.go(8.0); CHECK(r.said() == "beat");
    r.now.hour = 17.9f; r.go(); r.said();
    r.now.hour = 6.0f; r.go(); CHECK(r.said() == "");       // (set by hand: no hour struck)
    r.now.hour = 17.9f; r.go(); r.now.hour = 18.05f; r.now.night = 0.6f; r.go(); CHECK(r.said() == "six|dark");
    r.P.post({ sl::On::Message, sl::Who::Player, -1, "ring", 7.0f }); r.P.post({ sl::On::Message, sl::Who::Player, -1, "rung", 9.0f });
    r.go(); CHECK(r.said() == "ring 0"); CHECK(r.P.value("v") == 7.0f);
}

TEST_CASE("logic: use, targets, props and requests", "[sector][logic]") {
    Run r("area well disc 0 0 2 -1 3\ntarget plate box -1 0 10 1 2 10.2\ntarget behind box -1 0 20 1 2 20.2\nprop door at 1 0 0 hidden\n"
          "on use well \"DRINK\"\n  heal 30\n  sound splash at 0 1 0 volume 0.5\n  show door\n  turn door to 90 in 2\n  move door to 0 (1 + 1) 0\n  send opened value 4 to \"mill-2\"\non hit plate\n  say \"hit at {d}\"\n  set d = value\non shot in well\n  say \"bang\"\n");
    CHECK(r.P.offer({ 5, 0, 0 }) == -1);
    const int w = r.P.offer({ 1, 0, 0 });
    REQUIRE(w >= 0); CHECK(r.P.prompt(w) == "DRINK");
    CHECK_FALSE(r.P.motions()[0].shown);
    r.now.t = 100.0;
    r.P.use(w, { 1, 0, 0 }); r.go();
    REQUIRE(r.out.size() == 3);
    CHECK(r.out[0].what == sl::Ask::Heal); CHECK(r.out[0].value == 30.0f);
    CHECK(r.out[1].what == sl::Ask::Sound); CHECK(r.out[1].words == "splash"); CHECK(r.out[1].placed); CHECK(r.out[1].at.y == 1.0f); CHECK(r.out[1].value == 0.5f);
    CHECK(r.out[2].what == sl::Ask::Send); CHECK(r.out[2].words == "opened"); CHECK(r.out[2].more == "mill-2"); CHECK(r.out[2].value == 4.0f);
    const sl::Motion& m = r.P.motions()[0];
    CHECK(m.shown); CHECK(m.angle(101.0) == 45.0f); CHECK(m.angle(103.0) == 90.0f); CHECK(m.offset(100.0).y == 2.0f);
    // turned about its own hinge: the hinge itself only moves up
    const glm::vec3 hinge(m.pose(r.P.program().props[0], 103.0) * glm::vec4(1, 0, 0, 1));
    CHECK(glm::length(hinge - glm::vec3(1, 2, 0)) < 1e-4f);
    float along = 0.0f;
    CHECK(r.P.target_on({ 0, 1, 0 }, { 0, 1, 40 }, along) == 0); CHECK(std::abs(along - 0.25f) < 1e-4f);
    CHECK(r.P.target_on({ 5, 1, 0 }, { 5, 1, 40 }, along) == -1);
    r.said();
    r.P.post({ sl::On::Hit, sl::Who::Player, 0, {}, 25.0f }); r.P.post({ sl::On::Hit, sl::Who::Player, 1, {}, 25.0f }); r.P.post({ sl::On::Shot, sl::Who::Player, -1, {}, 0.0f, { 9, 0, 0 } }); r.go();
    CHECK(r.said() == "hit at 0"); CHECK(r.P.value("d") == 25.0f);
}

TEST_CASE("logic: what is kept comes back, and only that", "[sector][logic]") {
    Run r("keep best\non start\n  set best = 12.5\n  set other = 4\n");
    r.go();
    CHECK(r.P.kept() == "best 12.5\n");
    Run q("keep best\non message m\n  set other = 1\n");
    q.P.restore("best 12.5\nother 9\nnot a line\nnobody 3\n");
    CHECK(q.P.value("best") == 12.5f); CHECK(q.P.value("other") == 0.0f);
}

TEST_CASE("logic: no file can hold the game up", "[sector][logic]") {
    // for ever and ever: only its share of every frame, then stopped, then put to sleep
    Run r("on every 0.05\n  while 1\n    set a = a + 1\n  end\n");
    size_t frames = 0;
    for (; frames < 2000 && !r.P.asleep(); ++frames) { const size_t n = r.go(0.02, 500); REQUIRE(n <= 500); }
    CHECK(r.P.asleep()); CHECK_FALSE(r.P.why().empty());
    CHECK(r.go(1.0) == 0);
    // a flood of requests, of events and of rules is bounded
    Run f("on every 0.05\n  repeat 100\n    say \"x\"\n  end\non message m\n  wait 1000\n");
    for (int i = 0; i < 500; ++i) { for (int k = 0; k < 100; ++k) f.P.post({ sl::On::Message, sl::Who::Player, -1, "m" }); f.go(0.02, 5000); }
    CHECK(f.out.size() <= size_t(sl::kAsksBurst + 10.0f * sl::kAsksPerSecond + 2)); CHECK(f.P.dropped() > 0);
    // a hundred places awake with a beat each: their whole frame
    std::vector<Run> all;
    for (int i = 0; i < 100; ++i) all.emplace_back("area a disc 0 0 9\non every 0.05\n  if players in a > 0 and hour > 3\n    set k = (k + 1) % 100\n  end\non enter a by anyone\n  set k = 0\n");
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000; ++i) for (Run& q : all) q.go(0.016, 200);
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 1000.0;
    INFO(us << " microseconds a frame for 100 places");
    CHECK(us < 400.0);      // (some tens on this machine: room for a crowded one)
}

TEST_CASE("logic: a mistake is named with its line", "[sector][logic]") {
    sl::Program p; std::string e;
    CHECK_FALSE(sl::parse("", p, &e));
    CHECK_FALSE(sl::parse("vibe-logic 9\n", p, &e)); CHECK(e.find("version 9") != std::string::npos);
    CHECK(why("on enter nowhere\n").find("line 2") == 0);
    CHECK(why("on start\n  fly 3\n").find("`fly`") != std::string::npos);
    CHECK(why("on start\n  if 1\n  say \"x\"\n").find("end") != std::string::npos);
    CHECK_FALSE(why("on start\n  end\n").empty());
    CHECK_FALSE(why("on start\n  else\n").empty());
    CHECK_FALSE(why("on start\n  say \"no end\n").empty());
    CHECK_FALSE(why("on start\n  set hour = 3\n").empty());
    CHECK_FALSE(why("on start\n  set a = 1 2\n").empty());
    CHECK_FALSE(why("say \"x\"\n").empty());
    CHECK_FALSE(why("on start\n  set a = " + std::string(300, '(') + "1\n").empty());
    CHECK_FALSE(why("on start\n  set a = " + [] { std::string s; for (int i = 0; i < 60; ++i) s += "1+("; return s; }() + "1\n").empty());
    // any bytes at all: refused or read, never a crash - and what was read runs
    uint32_t d = 12345;
    const char* w[] = { "if a > 1\n", "if random(0, 2) > 1\n", "end\n", "end\n", "end\n", "else\n", "elseif a\n", "while a < 40\n", "repeat 3\n", "set a = a + 1\n", "set b = (a - 2) * -b / 0\n", "say \"x{a}\" 2\n", "wait 0\n", "wait b\n", "on every 2\n", "on message m\n", "send m value a\n", "turn p to a * 90 in b\n", "move p to a (b - 1) -3\n", "stop\n", "repeat (\n" };
    int read = 0;
    for (int k = 0; k < 20000; ++k) {
        std::string t = "vibe-logic 1\nprop p\non start\n";
        for (int i = 0; i < 9; ++i) { d = d * 1664525u + 1013904223u; t += w[(d >> 10) % std::size(w)]; if ((d >> 20) % 97 == 0) t.resize(t.size() - 3); }
        sl::Program q;
        if (!sl::parse(t, q, nullptr)) continue;
        ++read;
        sl::Place P(std::make_shared<sl::Program>(q)); std::vector<sl::Request> out; sl::Now n;
        for (int i = 0; i < 4; ++i) { n.t += 3.0; P.tick(n, 300, out); }
    }
    CHECK(read > 20);
}

TEST_CASE("logic: what goes round for ever keeps its speed", "[sector][logic]") {
    auto P = std::make_shared<sector_logic::Program>();
    std::string err;
    REQUIRE(sector_logic::parse("vibe-logic 1\nprop sails at 0 9 0 axis z\non start\n  while 1\n    turn sails by 360 in 10 steady\n    wait 10\n  end\n", *P, &err));
    sector_logic::Place p(P);
    std::vector<sector_logic::Request> out;
    double worst = 0.0; float last = -1.0f;
    for (int k = 0; k < 60 * 600; ++k) {      // (ten minutes)
        const double t = k / 60.0;
        p.tick({ t, 12.0f, 0.0f, 0.0f }, 100, out);
        const float a = p.motions()[0].angle(t);
        if (k > 2) { double d = double(a - last); d -= 360.0 * std::floor(d / 360.0); worst = std::max(worst, std::abs(d - 0.6)); }
        last = a;
    }
    CHECK(worst < 0.62);      // (never more than a frame's standstill where one round goes into the next)
    CHECK_FALSE(p.asleep());
    CHECK(std::abs(last) < 800.0f);
}

// What only goes round (`spin`) needs no rule: where it is follows from the clock, at any moment of a long day, awake or not.
TEST_CASE("logic: a part that spins by itself", "[sector][logic]") {
    auto P = std::make_shared<sector_logic::Program>();
    std::string err;
    REQUIRE(sector_logic::parse("vibe-logic 1\nprop lane at 10 50 0 axis y spin -12\nprop door at 1 0 0 axis y\n", *P, &err));
    CHECK(P->props[0].spin == -12.0f); CHECK(P->props[1].spin == 0.0f); CHECK(P->rules.empty());
    const sector_logic::Place p(P);
    const auto where = [&](double t) { return glm::vec3(p.motions()[0].pose(P->props[0], t) * glm::vec4(10, 50, 20, 1)); };
    CHECK(glm::length(where(0.0) - glm::vec3(10, 50, 20)) < 1e-3f);
    CHECK(glm::length(where(7.5) - glm::vec3(-10, 50, 0)) < 1e-3f);           // (a quarter turn, the other way round)
    CHECK(glm::length(where(30.0 * 100000) - glm::vec3(10, 50, 20)) < 1e-2f);  // (and after 100 000 rounds still in step)
    CHECK(p.motions()[1].pose(P->props[1], 99.0) == glm::mat4(1.0f));
    sector_logic::Program bad;
    CHECK_FALSE(sector_logic::parse("vibe-logic 1\nprop lane at 0 0 0 spin fast\n", bad, &err));
    CHECK_FALSE(sector_logic::parse("vibe-logic 1\nprop lane at 0 0 0 spin 9000\n", bad, &err));
}

// The shooting range's rules (levels/city/places/gallery/gallery.logic) stand round the targets the game itself sets out.
TEST_CASE("logic: the range's score knows every target of its lanes", "[sector][logic][gallery]") {
    const res::Blob b = res::read("asset:places/gallery/gallery.logic");
    REQUIRE(b.ok);
    auto P = std::make_shared<sector_logic::Program>();
    std::string err;
    const bool ok = sector_logic::parse(b.text(), *P, &err);
    INFO(err); REQUIRE(ok);
    CHECK(P->targets.size() == size_t(gallery_targets::count));
    sector_logic::Place p(P);
    for (int id = 0; id < gallery_targets::count; ++id) {
        const glm::vec3 c = gallery_targets::centre(id);
        float t = 1.0f;
        CHECK(p.target_on(c - glm::vec3(0, 0, 1), c + glm::vec3(0, 0, 1), t) >= 0);
    }
    // a minute of it: five hits, no more words than asked for, and it is over when it is over
    std::vector<sector_logic::Request> out;
    double t = 0.0; std::string title;
    const auto run = [&](double s) { for (const double e = t + s; t < e; t += 1.0 / 60.0) { out.clear(); p.tick({ t, 12.0f, 0.0f, 0.0f }, 1000, out); for (const auto& r : out) { if (r.what == sector_logic::Ask::Title) title = r.words; if (r.what == sector_logic::Ask::Send) p.post({ sector_logic::On::Message, sector_logic::Who::Player, -1, r.words, r.value }); } } };      // (a message goes round by the game)
    const sector_logic::Seen me{ 0, { -14.0f, 0.0f, 0.5f } };
    run(0.5); p.look(sector_logic::Who::Player, &me, 1); run(0.2);
    const int r = p.offer(me.at);
    REQUIRE(r >= 0); p.use(r, me.at); run(4.0);
    CHECK(p.offer(me.at) == -1);                     // (not offered again while it is on)
    CHECK(p.range_at(me.at)); CHECK_FALSE(p.range_at({ -14.0f, 0.0f, 12.0f }));
    for (int k = 0; k < 5; ++k) { p.post({ sector_logic::On::Hit, sector_logic::Who::Player, 0, {}, 10.0f, {} }); run(1.0); }
    run(62.0);
    CHECK(title == "5 POINTS");
    CHECK(p.offer(me.at) == r);
    CHECK_FALSE(p.asleep());
}
