// What happens in a place: engine/sector_logic.h.
#include "engine/sector_logic.h"
#include "engine/gallery_damage.h"
#include "engine/resource.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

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

// What rides on a `track` follows from the clock alone too: it stands at its stations, never jumps, and turns with its way.
TEST_CASE("logic: a train on its track", "[sector][logic]") {
    auto P = std::make_shared<sector_logic::Program>();
    std::string err;
    // a ring of 400 x 300 m with round corners, two stations; two trains half a round apart, the first of two cars
    std::string text = "vibe-logic 1\ntrack line speed 16 wait 10\n";
    std::vector<glm::vec2> c; const auto arc = [&](float x, float z, float a0) { for (int k = 0; k <= 8; ++k) { const float a = a0 + 1.5707963f * float(k) / 8.0f; c.push_back({ x + 60.0f * std::cos(a), z + 60.0f * std::sin(a) }); } };
    arc(140, 90, 0.0f); arc(-140, 90, 1.5707963f); arc(-140, -90, 3.1415927f); arc(140, -90, 4.712389f);
    for (size_t i = 0; i < c.size(); ++i) { char b[96]; std::snprintf(b, sizeof(b), "  via %.2f %.2f %.2f%s\n", double(c[i].x), 12.0 + (i > 9 && i < 27 ? 5.0 : 0.0), double(c[i].y), i == 4 || i == 22 ? " stop" : ""); text += b; }
    text += "prop head at 5 1 7 on line reach 6\nprop tail at 5 1 7 on line behind 14 reach 6\nprop other at 5 1 7 on line start 0.5 reach 6\n";
    INFO(text);
    REQUIRE(sector_logic::parse(text, *P, &err));
    const sector_logic::Track& T = *P->tracks[0];
    REQUIRE(T.stops.size() == 2); CHECK(T.round > T.length / 16.0 + 20.0);
    const sector_logic::Place p(P);
    const auto where = [&](int k, double t) { return glm::vec3(p.motions()[size_t(k)].pose(P->props[size_t(k)], t) * glm::vec4(5, 1, 7, 1)); };
    glm::vec3 last = where(0, 0.0); double fastest = 0.0, still = 0.0, hardest = 0.0, v0 = 0.0;
    for (int k = 1; k <= int(T.round * 60.0) + 60; ++k) {
        const double t = k / 60.0; const glm::vec3 at = where(0, t); const double v = double(glm::distance(at, last)) * 60.0;
        fastest = std::max(fastest, v); if (v < 0.01) still += 1.0 / 60.0; if (k > 1) hardest = std::max(hardest, std::abs(v - v0)); v0 = v; last = at;
        CHECK(std::abs(glm::distance(at, where(1, t)) - 14.0f) < 1.5f);
    }
    CHECK(fastest < 16.6); CHECK(fastest > 15.0); CHECK(still > 18.0); CHECK(hardest < 1.0);
    CHECK(glm::distance(where(0, 3.0), where(0, 3.0 + 1000.0 * T.round)) < 0.05f);
    CHECK(glm::distance(where(2, 0.0), where(0, 0.5 * T.round)) < 0.05f);
    // its front (east as it is built) looks the way it goes
    const glm::mat4 M = p.motions()[0].pose(P->props[0], 20.0); const glm::vec3 go = where(0, 20.1) - where(0, 19.9);
    CHECK(glm::dot(glm::normalize(glm::vec3(M[0])), glm::normalize(go)) > 0.98f); CHECK(M[1].y > 0.95f);
    sector_logic::Program bad;
    CHECK_FALSE(sector_logic::parse("vibe-logic 1\nprop a at 0 0 0 on nothing\n", bad, &err));
    CHECK_FALSE(sector_logic::parse("vibe-logic 1\ntrack t\n via 0 0 0 5 0 0\n", bad, &err));
    CHECK_FALSE(sector_logic::parse("vibe-logic 1\nvia 0 0 0\n", bad, &err));
    CHECK_FALSE(sector_logic::parse("vibe-logic 1\ntrack t speed 900\n", bad, &err));
}

// `pace`: slowly through the town, fast over the country, and in time slow enough again; the same everywhere is the same timetable as without it.
TEST_CASE("logic: a train that may go faster on part of its track", "[sector][logic]") {
    const auto ring = [](const char* at90, const char* at270) {
        std::string t = "vibe-logic 1\ntrack line speed 13 wait 20\n";
        for (int a = 0; a < 360; a += 3) {
            const float r = glm::radians(float(a)); char b[120];
            std::snprintf(b, sizeof(b), "  via %.2f 5 %.2f%s%s\n", double(600.0f * std::cos(r)), double(600.0f * std::sin(r)), a == 90 ? at90 : a == 270 ? at270 : "", a == 30 || a == 180 ? " stop left" : "");
            t += b;
        }
        return t + "prop car at 0 0 0 on line reach 4\n";
    };
    std::string err;
    sector_logic::Program plain, same, fast, bad;
    REQUIRE(sector_logic::parse(ring("", ""), plain, &err)); REQUIRE(sector_logic::parse(ring(" pace 13", ""), same, &err)); REQUIRE(sector_logic::parse(ring(" pace 26", " pace 13"), fast, &err));
    const auto &A = *plain.tracks[0], &B = *same.tracks[0], &F = *fast.tracks[0];
    CHECK(B.round == Catch::Approx(A.round).margin(0.2)); CHECK(F.round < A.round - 40.0);
    for (double t = 0.0; t < A.round; t += 0.37) CHECK(std::abs(A.metres(t) - B.metres(t)) < 1.0);
    double last = F.metres(0.0), v0 = 0.0, quickest = 0.0, slow = 0.0, hardest = 0.0; int stood = 0;
    for (int k = 1; k < int(F.round * 20.0); ++k) {
        const double t = k / 20.0, m = F.metres(t); double d = m - last; if (d < -0.5 * F.length) d += F.length;
        const double v = d * 20.0; const auto s = F.stand(t);
        CAPTURE(t, m, v);
        REQUIRE(d > -1e-6); hardest = std::max(hardest, std::abs(v - v0) * 20.0); v0 = v; last = m;
        const double a = m / F.length * 360.0; if (a > 91.0 && a < 269.0) quickest = std::max(quickest, v); else if (a < 89.0 || a > 271.0) slow = std::max(slow, v);
        if (s.since > 0.0) { ++stood; CHECK(std::abs(m - F.stops[size_t(s.stop)]) < 1e-6); } else if (s.since < -0.2) CHECK(std::abs(m - F.stops[size_t(s.stop)]) > 0.01);
        CHECK(s.left <= F.round);
    }
    CHECK(quickest > 24.0); CHECK(quickest < 26.2); CHECK(slow < 13.2); CHECK(hardest < 1.4); CHECK(stood > 790);
    CHECK_FALSE(sector_logic::parse(ring(" pace 0", ""), bad, &err));
}

// Its doors open on the platform's side while it stands there, the platform's own with them, and none is open while it moves.
TEST_CASE("logic: the doors of a train and of its platforms", "[sector][logic]") {
    auto P = std::make_shared<sector_logic::Program>();
    std::string err;
    REQUIRE(sector_logic::parse("vibe-logic 1\ntrack line speed 12 wait 20\n via 0 5 0 stop left  120 5 0  200 5 80  120 5 160 stop right  0 5 160  -80 5 80\n"
        "prop car at 0 0 0 on line reach 4\nprop leaf_l at 0 0 0 on line reach 4 door left 0.6\nprop leaf_r at 0 0 0 on line reach 4 door right -0.6\n"
        "prop next at 0 0 0 on line start 0.5 reach 4\nprop gate0 at 0 0 0 by line stop 0 slide 0 0 0.9\nprop gate1 at 0 0 0 by line stop 1 slide 0 0 0.9\n", *P, &err));
    const sector_logic::Track& T = *P->tracks[0];
    REQUIRE(T.side == std::vector<int8_t>{ 1, -1 }); REQUIRE(T.starts == std::vector<float>{ 0.0f, 0.5f });
    int left = 0, right = 0, open0 = 0; double shown = 0.0;
    for (int k = 0; k < int(T.round * 20.0); ++k) {
        const double t = k / 20.0; const auto s = T.stand(t);
        INFO("at " << t << " s: stop " << s.stop << ", since " << s.since << ", left " << s.left);
        const double speed = double(glm::distance(T.point(T.metres(t)), T.point(T.metres(t + 0.05)))) * 20.0;
        CHECK((s.since >= 0.0) == (std::abs(T.metres(t) - T.stops[size_t(s.stop)]) < 1e-6)); CHECK(s.since + s.left == Catch::Approx(20.0));
        const float l = P->props[1].slid(t).x, r = P->props[2].slid(t).x;
        CHECK((l >= 0.0f && l <= 0.6f && r <= 0.0f && r >= -0.6f)); CHECK((l == 0.0f || r == 0.0f));
        if (l != 0.0f || r != 0.0f) CHECK(speed < 1e-3);
        left += l > 0.59f; right += r < -0.59f;
        const float g = P->props[4].slid(t).z; open0 += g > 0.89f; CHECK(P->props[4].goes(t) == (g > 0.0f && g < 0.9f)); CHECK(g >= l * 1.49f);
        if (k) CHECK(std::abs(double(l) - shown) < 0.05); shown = double(l);
    }
    CHECK(left > 250); CHECK(right > 250); CHECK(open0 >= left);
    sector_logic::Program bad;
    CHECK_FALSE(sector_logic::parse("vibe-logic 1\ntrack t\n via 0 0 0 stop 90 0 0 90 0 90\nprop g at 0 0 0 by t stop 1 slide 1 0 0\n", bad, &err));
    CHECK_FALSE(sector_logic::parse("vibe-logic 1\ntrack t\n via 0 0 0 stop 90 0 0 90 0 90\nprop g at 0 0 0 on t door up 1\n", bad, &err));
}
