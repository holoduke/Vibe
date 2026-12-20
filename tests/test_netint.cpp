// LAN: what each player is told (2026-12-13, protocol 57; src/server/bits.h, replication.h, engine/net/car_interest.h).
// The bits on the wire, the numbers' error bounds, the fields that go only when they changed - over a link that
// loses packets and acknowledgements -, who counts as near, the rate's ceiling with nobody starved, an entity
// carried on along its way between two tellings, and the players' cars per client. Tag [netint].
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <vector>

#include "engine/net/block_delta.h"
#include "engine/net/car_interest.h"
#include "engine/net/car_clock.h"
#include "server/bits.h"
#include "server/replication.h"
#include "server/views.h"

using namespace vibe;
using namespace vibe::server;

namespace {

struct Rng {
    uint32_t s = 0x2545F491u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float u01() { return float(next() & 0xFFFFFFu) / float(0x1000000); }
    float in(float a, float b) { return a + (b - a) * u01(); }
};

Ent car_at(uint16_t id, glm::vec3 pos, float yaw = 0.0f, float speed = 0.0f) {
    npc::View v;
    v.id = id; v.kind = npc::Kind::Car; v.pose = speed != 0.0f ? npc::Pose::Drive : npc::Pose::Park;
    v.pos = pos; v.yaw = yaw; v.speed = speed; v.look = uint8_t(id * 7);
    Ent e; pack_view(v, e);
    return e;
}
Ent person_at(uint16_t id, glm::vec3 pos, float yaw = 0.0f, float speed = 0.0f) {
    npc::View v;
    v.id = id; v.kind = npc::Kind::Person; v.pose = speed != 0.0f ? npc::Pose::Walk : npc::Pose::Stand;
    v.pos = pos; v.yaw = yaw; v.speed = speed; v.look = uint8_t(id * 5);
    Ent e; pack_view(v, e);
    return e;
}

// the server's packets to a client and its acknowledgements back; a share of each is lost on the way
struct Link {
    ClientRep rep;
    Replica   rx;
    Rng       rng;
    float     lose = 0.0f, lose_ack = 0.0f;
    size_t    bytes = 0, largest = 0, packets = 0;
    bool tick(const std::vector<Ent>& ents, const Viewer& who, uint32_t t_ms, size_t budget = 0) {
        std::vector<uint8_t> pk, ack;
        if (!rep.build(ents, who, t_ms, double(t_ms), pk, budget)) return false;
        bytes += pk.size(); largest = std::max(largest, pk.size()); ++packets;
        if (lose > 0.0f && rng.u01() < lose) return true;
        REQUIRE(rx.receive(pk.data(), pk.size(), ack));
        if (ack.empty() || (lose_ack > 0.0f && rng.u01() < lose_ack)) return true;
        REQUIRE(rep.ack(ack.data(), ack.size()));
        return true;
    }
};
const Shown* find(const std::vector<Shown>& s, uint16_t id) { for (const Shown& x : s) if (x.id == id) return &x; return nullptr; }
Viewer at(glm::vec3 eye) { Viewer v; v.eye = eye; return v; }

}  // namespace

TEST_CASE("bits: values of any width come back as they went, and reading never runs past the end", "[netint]") {
    Rng rng;
    std::vector<uint8_t> buf;
    std::vector<std::pair<uint32_t, int>> put;
    std::vector<std::pair<int32_t, int>> put_s;
    size_t bits = 0;
    {
        BitWriter w(buf);
        for (int i = 0; i < 2000; ++i) {
            const int n = 1 + int(rng.next() % 32u);
            const uint32_t v = n == 32 ? rng.next() : rng.next() & ((1u << n) - 1u);
            w.put(v, n); put.push_back({ v, n });
            const int m = 2 + int(rng.next() % 23u);
            const int32_t sv = int32_t(rng.next() % (1u << m)) - (1 << (m - 1));
            REQUIRE(fits_s(sv, m));
            w.put_s(sv, m); put_s.push_back({ sv, m });
            bits += size_t(n + m);
        }
        CHECK(w.bits() == bits);
        CHECK(w.bytes() == (bits + 7) / 8);
    }
    CHECK(buf.size() == (bits + 7) / 8);
    BitReader r(buf.data(), buf.size());
    for (size_t i = 0; i < put.size(); ++i) {
        REQUIRE(r.get(put[i].second) == put[i].first);
        REQUIRE(r.get_s(put_s[i].second) == put_s[i].first);
    }
    CHECK(r.ok());
    CHECK(r.left() < 8);
    r.get(8);
    CHECK_FALSE(r.ok());
    CHECK(r.get(5) == 0);
    CHECK_FALSE(fits_s(1 << 16, 17));
    CHECK(fits_s(-(1 << 16), 17));
}

TEST_CASE("the wire's numbers: a place, a heading, a speed are off by no more than their unit allows", "[netint]") {
    Rng rng;
    for (int shift = 0; shift <= 3; ++shift) {
        const float reach = 1200.0f * float(1 << shift);
        const glm::vec3 eye(rng.in(-9000.0f, 9000.0f), rng.in(0.0f, 600.0f), rng.in(-9000.0f, 9000.0f));
        const Origin O = origin_of(eye, reach);
        CHECK(int(O.shift) == shift);
        for (int prec = 0; prec <= 2; ++prec) {
            const float u = unit_m(prec, shift);
            for (int i = 0; i < 400; ++i) {
                Ent e;
                const float a = rng.in(0.0f, 6.2831853f), d = rng.in(0.0f, reach);
                e.pos = eye + glm::vec3(std::cos(a) * d, rng.in(-200.0f, 200.0f) * float(1 << shift), std::sin(a) * d);
                e.yaw = rng.in(-3.14159f, 3.14159f); e.speed = rng.in(-60.0f, 60.0f); e.turn = rng.in(-1.0f, 1.0f); e.grade = rng.in(-0.3f, 0.3f);
                const QDyn q = quant(e, O, prec);
                REQUIRE_FALSE(q.abs);
                const Motion m = dequant(q, O);
                // (half a unit an axis, and the float's own grain this far from the middle of the world)
                REQUIRE(glm::distance(m.pos, e.pos) <= u * 0.5f * 1.7321f + 0.004f);
                float dy = std::abs(m.yaw - e.yaw); if (dy > 3.14159265f) dy = 6.2831853f - dy;
                REQUIRE(dy <= 3.14159265f / float(1 << yaw_bits(prec)) + 1e-4f);
                REQUIRE(std::abs(m.speed - e.speed) <= 0.0101f);
                REQUIRE(std::abs(m.turn - e.turn) <= 0.0051f);
                REQUIRE(std::abs(m.grade - e.grade) <= 0.0026f);
            }
        }
    }
    // the precision a tolerance asks for keeps the place within a quarter of it
    for (float d : { 1.0f, 30.0f, 110.0f, 130.0f, 400.0f, 500.0f, 2500.0f }) {
        const float tol = tol_of(d);
        for (int shift = 0; shift <= 3; ++shift) {
            const int p = prec_of(tol, shift);
            if (p > 0) CHECK(unit_m(p, shift) * 0.87f <= tol * 0.25f);
        }
    }
    CHECK(prec_of(tol_of(10.0f), 0) == 0);
    CHECK(prec_of(tol_of(200.0f), 0) == 1);
    CHECK(prec_of(tol_of(800.0f), 0) == 2);
    // what does not fit round the cell goes as a place of the world, to the centimetre
    {
        const Origin O = origin_of(glm::vec3(0.0f), 1000.0f);
        Ent e; e.pos = glm::vec3(7000.0f, 900.0f, -6000.0f);
        const QDyn q = quant(e, O, 0);
        CHECK(q.abs);
        CHECK(glm::distance(dequant(q, O).pos, e.pos) < 0.01f);
    }
    CHECK(tol_of(0.0f) == 0.06f);
    CHECK(tol_of(100000.0f) == 6.0f);
}

TEST_CASE("carried on: along the heading, round the turn, up the slope", "[netint]") {
    Motion m; m.pos = glm::vec3(10.0f, 5.0f, 20.0f); m.yaw = 1.5707963f; m.speed = 20.0f; m.grade = 0.1f;      // east, uphill
    glm::vec3 p; float y;
    predict(m, 2.0f, p, y);
    CHECK(glm::distance(p, glm::vec3(50.0f, 9.0f, 20.0f)) < 1e-3f);
    // a quarter of a circle of 100 m radius: turn = v / r
    m.grade = 0.0f; m.turn = 0.2f;
    predict(m, 3.14159265f / 2.0f / 0.2f, p, y);
    CHECK(glm::distance(p, glm::vec3(110.0f, 5.0f, 120.0f)) < 0.01f);       // (turning right from east: toward +z)
    CHECK(std::abs(std::abs(y) - 3.14159265f) < 1e-3f);
    // the arc in small steps is the arc in one
    Motion s = m; glm::vec3 q = m.pos; float qy = m.yaw;
    for (int i = 0; i < 100; ++i) { s.pos = q; s.yaw = qy; predict(s, 0.03f, q, qy); }
    predict(m, 3.0f, p, y);
    CHECK(glm::distance(p, q) < 0.01f);
    // backward a little: where it came from
    predict(m, -0.2f, p, y);
    CHECK(p.x < m.pos.x);
}

TEST_CASE("only the fields that changed go, and a link that loses packets and acknowledgements never leaves the client wrong", "[netint]") {
    Rng rng;
    std::vector<Ent> ents;
    struct Mover { glm::vec3 pos; float yaw, speed; uint8_t pose; };
    std::vector<Mover> mv;
    for (uint16_t i = 0; i < 40; ++i) {
        Mover m{ glm::vec3(rng.in(-60.0f, 60.0f), 0.0f, rng.in(-60.0f, 60.0f)), rng.in(-3.0f, 3.0f), 0.0f, 0 };
        mv.push_back(m);
        ents.push_back(i % 2 ? car_at(i, m.pos, m.yaw) : person_at(i, m.pos, m.yaw));
    }
    Link L;
    L.lose = 0.3f; L.lose_ack = 0.3f;
    uint32_t t = 1000;
    const Viewer who = at(glm::vec3(0.0f, 1.7f, 0.0f));
    for (int k = 0; k < 400; ++k, t += 100) {
        for (uint16_t i = 0; i < 40; ++i) {
            Mover& m = mv[i];
            // (now and then: another speed, another heading, another pose - and back again)
            if (rng.u01() < 0.06f) m.speed = rng.u01() < 0.4f ? 0.0f : rng.in(0.5f, i % 2 ? 14.0f : 1.6f);
            if (rng.u01() < 0.05f) m.yaw = rng.in(-3.0f, 3.0f);
            if (rng.u01() < 0.04f) m.pose = uint8_t(rng.next() % 3u);
            m.pos += glm::vec3(std::sin(m.yaw), 0.0f, -std::cos(m.yaw)) * (m.speed * 0.1f);
            npc::View v;
            v.id = i; v.kind = i % 2 ? npc::Kind::Car : npc::Kind::Person;
            v.pose = i % 2 ? (m.speed != 0.0f ? npc::Pose::Drive : npc::Pose::Park) : npc::Pose(m.pose);
            v.pos = m.pos; v.yaw = m.yaw; v.speed = m.speed; v.look = uint8_t(i * 3); v.mood = uint8_t(m.pose);
            pack_view(v, ents[i]);
        }
        L.tick(ents, who, t);
    }
    // everybody stops; a clean second later the client has exactly what the server has
    for (uint16_t i = 0; i < 40; ++i) { ents[i].speed = 0.0f; }
    L.lose = L.lose_ack = 0.0f;
    for (int k = 0; k < 12; ++k, t += 100) L.tick(ents, who, t);
    std::vector<Shown> sh;
    L.rx.advance(double(t)); L.rx.sample(double(t) + 1000.0, Cls::View, sh);
    REQUIRE(sh.size() == 40);
    for (const Shown& s : sh) {
        const Ent& e = ents[s.id];
        INFO("entity " << s.id);
        CHECK(glm::distance(s.pos, e.pos) < tol_of(glm::distance(who.eye, e.pos)) + 0.03f);
        CHECK(s.speed == 0.0f);
        REQUIRE(s.slow_n == e.slow_n);
        CHECK(std::memcmp(s.slow, e.slow, e.slow_n) == 0);
    }
    // and with everything acknowledged and standing, the server has nothing more to say but its beat
    const size_t before = L.bytes;
    for (int k = 0; k < 20; ++k, t += 100) L.tick(ents, who, t);
    CHECK(L.bytes - before <= 6 * 8);
    // a change of one byte of the slow part costs a few bytes, not the whole part
    { npc::View v; REQUIRE(unpack_view(*find(sh, 4), v)); }
    const size_t b0 = L.bytes;
    ents[4].slow[6] ^= 1;
    L.tick(ents, who, t); t += 100;
    CHECK(L.bytes - b0 <= 15 + 6 + 8);
    L.rx.advance(double(t)); L.rx.sample(double(t) + 1000.0, Cls::View, sh);
    CHECK(std::memcmp(find(sh, 4)->slow, ents[4].slow, 16) == 0);
}

TEST_CASE("who counts as near: what he closes in on, what he aims at, what howls - and less of what is behind him", "[netint]") {
    Viewer v = at(glm::vec3(0.0f));
    Ent car = car_at(1, glm::vec3(0.0f, 0.0f, -300.0f));           // 300 m ahead (heading 0 looks toward -z)
    CHECK(seen_dist(v, car) == 300.0f);
    // he drives toward it at 40 m/s: a second and a half nearer
    v.vel = glm::vec3(0.0f, 0.0f, -40.0f);
    CHECK(std::abs(seen_dist(v, car) - 240.0f) < 0.01f);
    v.vel = glm::vec3(0.0f);
    // it drives toward him
    Ent coming = car_at(2, glm::vec3(0.0f, 0.0f, -300.0f), 3.14159265f, 30.0f);
    CHECK(std::abs(seen_dist(v, coming) - 255.0f) < 0.01f);
    // behind his back: a third further - but in front as it is
    v.look = glm::vec2(0.0f, 1.0f);
    float front = 0.0f;
    CHECK(std::abs(seen_dist(v, car, &front) - 390.0f) < 0.01f);
    CHECK(front == 300.0f);
    v.look = glm::vec2(0.0f, -1.0f);
    CHECK(seen_dist(v, car) == 300.0f);
    // his crosshair is on it: as near as can be
    v.has_aim = true; v.aim = glm::vec3(0.5f, 0.5f, -299.0f);
    CHECK(seen_dist(v, car) == 5.0f);
    v.has_aim = false;
    // a siren counts double
    car.urgent = true;
    CHECK(seen_dist(v, car) == 150.0f);
    car.urgent = false;
    // high in the air he sees three times as far - what moves; a door is seen as far as it is drawn
    v.see = see_of_height(400.0f);
    CHECK(v.see == 3.0f);
    CHECK(seen_dist(v, car) == 100.0f);
    Ent door; door.cls = Cls::Door; door.at = car.at;
    CHECK(seen_dist(v, door) == 300.0f);
    CHECK(see_of_height(0.0f) == 1.0f);

    // through the packets: a car 2 km off is told to a client high up and not to one on the ground; one 800 m
    // behind a client's back stays known when he turns away; what he aims at is told as if it were beside him
    std::vector<Ent> ents{ car_at(1, glm::vec3(0.0f, 0.0f, -2000.0f)), car_at(2, glm::vec3(0.0f, 0.0f, -800.0f)) };
    Link ground, air;
    Viewer g = at(glm::vec3(0.0f)), a = at(glm::vec3(0.0f, 500.0f, 0.0f));
    a.see = see_of_height(500.0f);
    ground.tick(ents, g, 1000); air.tick(ents, a, 1000);
    CHECK(ground.rep.stats().relevant == 1);
    CHECK(air.rep.stats().relevant == 2);
    g.look = glm::vec2(0.0f, 1.0f);                                  // he turns his back on it
    ground.tick(ents, g, 1100);
    CHECK(ground.rep.stats().relevant == 1);
    CHECK(ground.rep.stats().band[2] == 1);
    g.has_aim = true; g.aim = ents[1].pos;                           // ... and aims at it over his shoulder
    ground.tick(ents, g, 1200);
    CHECK(ground.rep.stats().band[0] == 1);
}

TEST_CASE("a rate for each client: never over it, the near first, and nobody starves", "[netint]") {
    // 600 cars that all turn round the client in rings: 200 near, 200 mid, 200 far - at a rate of 2 kB/s
    std::vector<Ent> ents;
    auto place = [](uint16_t i, float phase) {
        const float r = i < 200 ? 60.0f : i < 400 ? 250.0f : 700.0f, a = float(i) * 0.37f + phase;
        return glm::vec3(r * std::cos(a), 0.0f, r * std::sin(a));
    };
    for (uint16_t i = 0; i < 600; ++i) ents.push_back(car_at(i, place(i, 0.0f)));
    Link L;
    L.rep.set_budget(16000);
    const Viewer who = at(glm::vec3(0.0f));
    uint32_t t = 1000, waited = 0;
    size_t worst_second = 0, second = 0;
    const int kTicks = 400;
    for (int k = 0; k < kTicks; ++k, t += 100) {
        // (every car creeps along its ring by 2 cm a step, the far ones by 7 times that: all of them are wrong all the time)
        for (uint16_t i = 0; i < 600; ++i) { ents[i].pos = place(i, float(k) * 0.0003f); ents[i].at = ents[i].pos; }
        const size_t b0 = L.bytes;
        L.tick(ents, who, t);
        waited += L.rep.stats().waiting;
        second += L.bytes - b0;
        if (k % 10 == 9) { if (k >= 10) worst_second = std::max(worst_second, second); second = 0; }
    }
    CHECK(waited > 0);                                   // the rate did bind
    CHECK(worst_second <= 2000 + 16);                    // 2 kB/s, whatever the scene (after the first second's saved-up packet)
    CHECK(L.bytes <= size_t(2000) * size_t(kTicks / 10) + kBudget);
    CHECK(L.rx.known() == 600);                          // and yet everybody is known
    CHECK(L.rep.stats().band[0] == 200);
    CHECK(L.rep.stats().band[1] == 200);
    CHECK(L.rep.stats().band[2] == 200);
    // nobody is left behind: every car as the client has it is where it was a few seconds ago at worst, the near ones closer
    std::vector<Shown> sh;
    L.rx.advance(double(t)); L.rx.sample(double(t), Cls::View, sh);
    float worst = 0.0f, worst_near = 0.0f;
    for (const Shown& s : sh) {
        const float e = glm::distance(glm::vec2(s.pos.x, s.pos.z), glm::vec2(ents[s.id].pos.x, ents[s.id].pos.z));
        worst = std::max(worst, e);
        if (s.id < 200) worst_near = std::max(worst_near, e);
    }
    CHECK(worst < 15.0f);                                 // (five times more is wrong than the rate lets through: everybody is late alike, by his own tolerance)
    CHECK(worst_near < 1.0f);
    // the rate set higher lets more through
    Link H;
    H.rep.set_budget(64000);
    uint32_t t2 = 1000;
    for (int k = 0; k < 50; ++k, t2 += 100) {
        for (uint16_t i = 0; i < 600; ++i) { ents[i].pos = place(i, float(k) * 0.0003f); ents[i].at = ents[i].pos; }
        H.tick(ents, who, t2);
    }
    CHECK(H.bytes > 2000 * 5 * 2);
    CHECK(H.bytes <= size_t(8000) * 5 + kBudget);
    CHECK(H.largest <= kBudget);
}

TEST_CASE("on its way between two tellings: a car round a bend and a walker on a straight line cost next to nothing and are where the server has them", "[netint]") {
    // a ring road of 318 m radius, a car at 25 m/s on it (a path and how far along it: s = 25 t), the client in the
    // middle; and somebody who walks a straight line past him
    const float R = 2000.0f / 6.2831853f, V = 25.0f;
    auto car_true = [&](double ms, glm::vec3& p, float& yaw) {
        const float a = float(ms) * 0.001f * V / R;
        p = glm::vec3(R * std::sin(a), 0.0f, -R * std::cos(a));
        yaw = a + 1.5707963f;                                         // (clockwise seen from above: heading = the tangent)
    };
    auto walker_true = [&](double ms) { return glm::vec3(-40.0f + 1.4f * float(ms) * 0.001f, 0.0f, 12.0f); };
    std::vector<Ent> ents(2);
    Link L;
    const Viewer who = at(glm::vec3(0.0f, 1.7f, 0.0f));
    float worst_car = 0.0f, worst_walk = 0.0f, worst_step = 0.0f, least_step = 1e9f;
    glm::vec3 last(0.0f); bool have = false;
    for (int ms = 0; ms <= 40000; ms += 10) {
        const uint32_t t = 1000u + uint32_t(ms);
        if (ms % 100 == 0) {
            glm::vec3 p; float yaw;
            car_true(ms, p, yaw);
            ents[0] = car_at(1, p, yaw, V); ents[0].turn = V / R;
            ents[1] = person_at(2, walker_true(ms), 1.5707963f, 1.4f);
            L.tick(ents, who, t);
        }
        L.rx.advance(double(t));
        std::vector<Shown> sh; L.rx.sample(double(t), Cls::View, sh);
        if (ms < 1000) continue;
        REQUIRE(sh.size() == 2);
        const Shown* c = find(sh, 1); const Shown* w = find(sh, 2);
        glm::vec3 p; float yaw;
        car_true(double(ms) - double(kDelayMs), p, yaw);
        worst_car = std::max(worst_car, glm::distance(c->pos, p));
        worst_walk = std::max(worst_walk, glm::distance(w->pos, walker_true(double(ms) - double(kDelayMs))));
        if (have) { const float st = glm::distance(c->pos, last); worst_step = std::max(worst_step, st); least_step = std::min(least_step, st); }
        last = c->pos; have = true;
    }
    // where the server had them kDelayMs ago, within what a place 318 m (12 m .. 40 m) off may be wrong
    CHECK(worst_car < tol_of(R) + 0.1f);
    CHECK(worst_walk < 0.12f);
    // 25 m/s x 10 ms = 0.25 m a sample: no jump, no standing still
    CHECK(worst_step < 0.30f);
    CHECK(least_step > 0.20f);
    // 400 steps of the world, two things that moved in every one of them: a handful of records
    CHECK(L.rep.stats().motions <= 12);
    CHECK(L.bytes < 1000);                                // (most of it the beats: 8 bytes, two and a half a second)
    INFO("records with a motion " << L.rep.stats().motions << ", bytes " << L.bytes);
    // the car brakes to a stand in 2 s: told while it changes, right at the end
    for (int ms = 40100; ms <= 44000; ms += 100) {
        const float v = std::max(0.0f, V - 12.5f * float(ms - 40000) * 0.001f);
        ents[0].pos += glm::vec3(std::sin(ents[0].yaw), 0.0f, -std::cos(ents[0].yaw)) * (v * 0.1f);
        ents[0].speed = v; ents[0].turn = 0.0f; ents[0].at = ents[0].pos;
        L.tick(ents, who, 1000u + uint32_t(ms));
    }
    std::vector<Shown> sh;
    L.rx.advance(46000.0); L.rx.sample(46000.0, Cls::View, sh);
    CHECK(glm::distance(find(sh, 1)->pos, ents[0].pos) < tol_of(R) + 0.1f);
    CHECK(find(sh, 1)->speed == 0.0f);
}

TEST_CASE("a client that hears nothing carries nothing on for long; a late packet is not acknowledged", "[netint]") {
    std::vector<Ent> ents{ car_at(1, glm::vec3(0.0f, 0.0f, -50.0f), 1.5707963f, 20.0f) };
    Link L;
    const Viewer who = at(glm::vec3(0.0f));
    L.tick(ents, who, 1000);
    std::vector<Shown> sh;
    L.rx.advance(1500.0); L.rx.sample(1500.0, Cls::View, sh);
    REQUIRE(sh.size() == 1);
    CHECK(std::abs(sh[0].pos.x - 20.0f * 0.35f) < 0.05f);             // carried on: 350 ms at 20 m/s
    L.rx.sample(60000.0, Cls::View, sh);                               // the server fell silent a minute ago
    CHECK(std::abs(sh[0].pos.x - 20.0f * float(kHoldMs) * 0.001f) < 0.05f);
    // two packets arrive the wrong way round: the older one is not taken in and not acknowledged - it is told again
    ClientRep rep; Replica rx;
    std::vector<uint8_t> p1, p2, ack;
    std::vector<Ent> two{ car_at(1, glm::vec3(0.0f, 0.0f, -50.0f)), car_at(2, glm::vec3(10.0f, 0.0f, -50.0f)) };
    std::vector<Ent> first{ two[0] };
    REQUIRE(rep.build(first, who, 1000, 1000.0, p1));
    REQUIRE(rep.build(two, who, 1100, 1100.0, p2));
    REQUIRE(rx.receive(p2.data(), p2.size(), ack));
    REQUIRE(rep.ack(ack.data(), ack.size()));
    REQUIRE(rx.receive(p1.data(), p1.size(), ack));
    CHECK(ack.empty());
    CHECK(rx.known() == 1);                                            // (only what the newer packet named)
    // a damaged packet is refused whole
    p2[p2.size() / 2] ^= 0x5A; p2.resize(p2.size() - 3);
    Replica fresh;
    fresh.receive(p2.data(), p2.size(), ack);
    CHECK(fresh.known() <= 2);
}

TEST_CASE("the players' cars, per client: every state near, fewer far off, a parked one now and then", "[netint]") {
    using namespace vibe::net;
    CarInterest ci;
    float pose[7] = { 1, 2, 3, 0, 0, 0, 1 };
    auto run = [&](uint32_t peer, uint16_t key, float dist, bool driven, bool moving, double from_ms, double secs) {
        int n = 0;
        for (double t = from_ms; t < from_ms + secs * 1000.0; t += 1000.0 / 30.0) {
            if (moving) pose[0] += 0.5f;
            if (ci.pass(peer, key, dist, pose, sizeof(pose), driven, false, t)) ++n;
        }
        return n;
    };
    // driven, 30 states a second for 10 s
    CHECK(run(7, 100, 50.0f, true, true, 0.0, 10.0) == 300);
    const int mid = run(7, 101, 800.0f, true, true, 0.0, 10.0);
    CHECK(mid >= 95); CHECK(mid <= 105);
    const int far = run(7, 102, 2000.0f, true, true, 0.0, 10.0);
    CHECK(far >= 19); CHECK(far <= 22);
    const int very = run(7, 103, 9000.0f, true, true, 0.0, 10.0);
    CHECK(very >= 5); CHECK(very <= 7);
    // parked beside him, a state a second for a minute: three times, then every five seconds
    int n = 0;
    for (int s = 0; s < 60; ++s) if (ci.pass(7, 104, 20.0f, pose, sizeof(pose), false, false, 100000.0 + s * 1000.0)) ++n;
    CHECK(n >= 13); CHECK(n <= 15);
    // it is pushed: at once
    pose[1] += 1.0f;
    CHECK(ci.pass(7, 104, 20.0f, pose, sizeof(pose), false, false, 160100.0));
    // somebody gets in far away: at once; a jump: at once
    CHECK(ci.pass(7, 103, 9000.0f, pose, sizeof(pose), false, false, 10010.0));
    CHECK(ci.pass(7, 103, 9000.0f, pose, sizeof(pose), false, true, 10020.0));
    // each client has his own count
    CHECK(ci.pass(8, 104, 20.0f, pose, sizeof(pose), false, false, 160100.0));
    ci.forget(7);
    CHECK(ci.size() == 1);
}

TEST_CASE("a fleet's block goes as what changed in it, and comes back whole", "[netint]") {
    using namespace vibe::net;
    Rng rng;
    std::vector<uint8_t> prev, have, out;
    std::vector<uint8_t> cur(600);
    for (uint8_t& b : cur) b = uint8_t(rng.next());
    // the first one: whole, one byte more
    block_encode(prev, cur.data(), cur.size(), out);
    CHECK(out.size() == cur.size() + 1);
    REQUIRE(block_decode(out.data(), out.size(), have));
    CHECK(have == cur);
    size_t total = 0;
    for (int k = 0; k < 200; ++k) {
        prev = cur;
        // one unit of ten moves: twelve bytes of its sixty change; now and then the block grows or shrinks
        const size_t at = 60 * (rng.next() % 10u) + 8;
        for (size_t i = 0; i < 12 && at + i < cur.size(); ++i) cur[at + i] = uint8_t(rng.next());
        if (k % 37 == 5) cur.resize(cur.size() + 60, uint8_t(k));
        if (k % 53 == 7) cur.resize(cur.size() - 60);
        block_encode(prev, cur.data(), cur.size(), out);
        total += out.size();
        REQUIRE(out.size() <= cur.size() + 1);
        REQUIRE(block_decode(out.data(), out.size(), have));
        REQUIRE(have == cur);
    }
    CHECK(total < 200 * 40);                              // (a tenth of the 600 bytes a telling, and less)
    // nothing changed: a few bytes
    block_encode(cur, cur.data(), cur.size(), out);
    CHECK(out.size() == 3);
    REQUIRE(block_decode(out.data(), out.size(), have));
    CHECK(have == cur);
    // everything changed: the whole block, never more than one byte over
    prev = cur;
    for (uint8_t& b : cur) b = uint8_t(b + 1);
    block_encode(prev, cur.data(), cur.size(), out);
    CHECK(out.size() == cur.size() + 1);
    // changes for a block the receiver does not have, and damaged bytes: refused
    std::vector<uint8_t> none;
    block_encode(prev, prev.data(), prev.size(), out);
    CHECK_FALSE(block_decode(out.data(), out.size(), none));
    const uint8_t bad[5] = { 1, 10, 0, 200, 5 };
    have = cur;
    CHECK_FALSE(block_decode(bad, sizeof(bad), have));
    CHECK(have.empty());
}

TEST_CASE("A fall uses the host's stance, affected side and recovery time over a lossy link","[netint][getup]") {
    std::vector<npc::View> views(1);
    auto& p=views[0];
    p.id=0; p.pos={1,0,-2}; p.look=18; p.mood=0x13;
    std::vector<ViewCut> cut;
    const auto observer=at({0,1.65f,0});
    const auto fall=game::Fall::begin(17,7.2f);
    const auto cue=fall.cue(game::Landing::Back,-1,39211);
    for (int late : {0,1660,13900}) {
        CAPTURE(late);
        Link link;
        link.lose=.28f; link.lose_ack=.2f;
        int seen=0;
        cut.clear();
        // Start after the original collision, including well into a limp.
        for (int ms=late;ms<late+2000;ms+=50) {
            const uint32_t t=5000+ms;
            p.recovery=cue;
            p.recovery.elapsed=.001f*float(ms);
            p.pose=ms<3500 ? npc::Pose::Stand:npc::Pose::Walk;
            std::vector<Ent> ents;
            views_to_ents(views,t,cut,ents);
            REQUIRE(ents.size()==1);
            REQUIRE(ents[0].slow_n==16);
            link.tick(ents,observer,t);
            link.rx.advance(t);
            std::vector<Shown> shown;
            link.rx.sample(t,Cls::View,shown);
            if (shown.empty() || ms<late+500) continue;
            npc::View remote;
            REQUIRE(unpack_view(shown[0],remote));
            REQUIRE(remote.mood==p.mood);
            const auto& r=remote.recovery;
            REQUIRE(r.active());
            CHECK(r.serial==cue.serial);
            CHECK(r.seed==cue.seed);
            CHECK(r.face==cue.face);
            CHECK(r.result==cue.result);
            CHECK_FALSE(r.right);
            CHECK(std::abs(r.elapsed-(ms-float(kDelayMs))*.001f)<.12f);
            ++seen;
        }
        REQUIRE(seen>10);
    }
}

TEST_CASE("Recovery packets expire, reject impossible poses and preserve seat targets","[netint][getup]") {
    npc::View v;
    v.look=7;
    v.mood=0x40|npc::mood_byte(npc::Mood::Gather,npc::kRingPhone);
    v.recovery=game::Fall::begin(7,4.f).cue(game::Landing::Side,1,123);
    Ent e;
    pack_view(v,e);
    Shown s{};
    s.cls=Cls::View; s.slow_n=e.slow_n; s.slow_tick=e.slow_tick;
    std::copy_n(e.slow,e.slow_n,s.slow);
    npc::View out;
    REQUIRE(unpack_view(s,out));
    REQUIRE(out.recovery.active());
    CHECK(out.recovery.right);
    CHECK(out.mood==v.mood);
    CHECK(npc::manner_of(out.mood)==npc::kRingPhone);
    s.slow_age=8.f;
    REQUIRE(unpack_view(s,out));
    CHECK_FALSE(out.recovery.active());
    s.slow_age=0;
    s.slow[7]|=12;
    REQUIRE_FALSE(unpack_view(s,out));
    v.act=npc::Act::SitDown;
    v.aim={1.5f,.5f,-3.f};
    pack_view(v,e);
    std::copy_n(e.slow,e.slow_n,s.slow);
    REQUIRE(unpack_view(s,out));
    CHECK_FALSE(out.recovery.active());
    CHECK(glm::distance(v.aim,out.aim)<.01f);
}

TEST_CASE("a car the world carries on in leaps is an even car to a client", "[netint]") {
    // a commuter at the far level: 22 m/s, put on 26.4 m every twelfth step, standing in between; 600 m from the client
    std::vector<npc::View> views(1);
    std::vector<ViewCut> cut;
    Link L;
    const Viewer who = at(glm::vec3(0.0f, 1.7f, 0.0f));
    float worst_step = 0.0f, least_step = 1e9f, worst_off = 0.0f;
    glm::vec3 last(0.0f); bool have = false;
    for (int ms = 0; ms <= 30000; ms += 10) {
        const uint32_t t = 1000u + uint32_t(ms);
        if (ms % 100 == 0) {
            const int step = ms / 100;
            npc::View& v = views[0];
            v.id = 0; v.kind = npc::Kind::Car; v.pose = npc::Pose::Drive; v.yaw = 1.5707963f; v.speed = 22.0f;
            v.pos = glm::vec3(-300.0f + 22.0f * 1.2f * float(step / 12), 0.0f, -600.0f);
            std::vector<Ent> ents;
            views_to_ents(views, t, cut, ents);
            REQUIRE(ents.size() == 1);
            L.tick(ents, who, t);
        }
        L.rx.advance(double(t));
        std::vector<Shown> sh; L.rx.sample(double(t), Cls::View, sh);
        if (ms < 3000 || sh.empty()) continue;                       // (the first leap has to be seen before it is known to leap)
        if (have) { const float st = sh[0].pos.x - last.x; worst_step = std::max(worst_step, st); least_step = std::min(least_step, st); }
        last = sh[0].pos; have = true;
        worst_off = std::max(worst_off, std::abs(sh[0].pos.x - (-300.0f + 22.0f * float(ms - int(kDelayMs)) * 0.001f)));
    }
    CHECK(worst_step < 0.40f);                // 22 m/s x 10 ms = 0.22 m a sample: no leap of 26 m ...
    CHECK(least_step > 0.10f);                // ... and no standing second
    CHECK(worst_off < 28.0f);                 // (within a leap of where the world has it)
    CHECK(L.rep.stats().motions <= 8);        // 300 steps: told a handful of times
}

// ---------------------------------------------------------------------------------------------------------------
// protocol 60: the players' states per receiver (engine/net/player_stream.h), haze, the acceleration, the notice
// ---------------------------------------------------------------------------------------------------------------
#include "engine/net/player_stream.h"
#include "engine/net/version_notice.h"

namespace {

net::PackedState ps_walker(float x, float y, float z, float vx, float vz, float yaw = 0.0f) {
    net::PlayerState s;
    s.px = x; s.py = y; s.pz = z; s.vx = vx; s.vz = vz; s.yaw = yaw;
    s.flags = net::kFlagGround; s.wish_yaw = yaw; s.wish_push = (vx != 0.0f || vz != 0.0f) ? 1.0f : 0.0f;
    s.move = (vx != 0.0f || vz != 0.0f) ? net::kMoveFwd : 0;
    return net::pack_state(s);
}
// a sender's stream to one receiver, the receiver's acknowledgement back; a share of each is lost on the way
struct PsLink {
    net::PlayerFeed tx;
    net::PlayerRx   rx;
    Rng             rng;
    float           lose = 0.0f, lose_ack = 0.0f;
    size_t          bytes = 0, packets = 0, states = 0;
    std::vector<net::PlayerRx::Got> have;      // the newest state of each player the receiver took in
    std::vector<net::PlayerRx::Got> got;       // ... and this tick's
    std::vector<uint32_t> alive;
    void tick(double now_ms, const net::PsView& him, const net::PlayerFeed::Subject* subj, int n) {
        std::vector<uint8_t> pk;
        got.clear();
        if (!tx.build(now_ms, uint32_t(now_ms), him, subj, n, false, 0, pk)) return;
        bytes += pk.size() + 5; ++packets;      // (+ the type and the time: net.cpp's head)
        if (lose > 0.0f && rng.u01() < lose) return;
        REQUIRE(rx.read(pk.data(), pk.size(), uint32_t(now_ms), got, alive));
        states += got.size();
        for (const auto& g : got) {
            bool f = false;
            for (auto& h : have) if (h.id == g.id) { h = g; f = true; }
            if (!f) have.push_back(g);
        }
        if (rx.ack_ok() && !(lose_ack > 0.0f && rng.u01() < lose_ack)) tx.acked(rx.ack());
    }
    const net::PlayerRx::Got* of(uint32_t id) const { for (const auto& h : have) if (h.id == id) return &h; return nullptr; }
};
void same_but_place(const net::PackedState& a, const net::PackedState& b) {
    for (int k = 0; k < 3; ++k) {
        CHECK(std::abs(a.p[k] - b.p[k]) <= 0.0011f + std::abs(b.p[k]) * 2e-7f);      // (half a millimetre, and a float's own step far out)
        CHECK(std::abs(a.v[k] - b.v[k]) <= net::kPsVelUnit * 0.51f);
    }
    net::PackedState x = a, y = b;
    std::memset(x.p, 0, sizeof(x.p)); std::memset(x.v, 0, sizeof(x.v));
    std::memset(y.p, 0, sizeof(y.p)); std::memset(y.v, 0, sizeof(y.v));
    CHECK(std::memcmp(&x, &y, sizeof(x)) == 0);                                       // every other field to the bit
}

}  // namespace

TEST_CASE("a player's state against the one the receiver has: only what changed, and it comes back as it went", "[netint]") {
    Rng rng;
    net::PackedState base = ps_walker(1640.0f, 44.5f, 565.0f, 0.0f, 0.0f);
    // nothing changed: nothing but the mask
    {
        const net::StateDelta d = net::state_delta(base, base);
        CHECK(d.mask == 0u);
    }
    size_t bits_walk = 0;
    for (int i = 0; i < 4000; ++i) {
        net::PackedState cur = base;
        const int what = int(rng.next() % 6u);
        if (what <= 2) { cur.p[0] += rng.in(-0.3f, 0.3f); cur.p[2] += rng.in(-0.3f, 0.3f); cur.p[1] += rng.in(-0.02f, 0.02f); cur.yaw = uint16_t(cur.yaw + (rng.next() % 200u)); }
        if (what == 1) { cur.v[0] = rng.in(-6.0f, 6.0f); cur.v[2] = rng.in(-6.0f, 6.0f); cur.wish_yaw = uint8_t(rng.next()); }
        if (what == 3) { cur.p[0] += rng.in(-7.0f, 7.0f); cur.v[1] = rng.in(-30.0f, 30.0f); cur.flags ^= net::kFlagGround; }
        if (what == 4) { cur.p[2] += 4000.0f; cur.v[0] = 900.0f; cur.health = uint8_t(rng.next() % 101u); cur.shot_seq++; cur.ride_key = uint16_t(rng.next()); }      // (a jump, a flight: the floats themselves)
        if (what == 5) { cur.seat = 0x81; cur.seat_t = uint8_t(rng.next()); cur.seat_off[1] = int8_t(rng.next()); cur.weapon = 2; cur.crouch = uint8_t(rng.next()); cur.lean = 9; cur.aim_dist = 77; cur.wish_push = 31; cur.body = 0x12; cur.move = 5; cur.pitch = int16_t(rng.next()); }
        const net::StateDelta d = net::state_delta(base, cur);
        std::vector<uint8_t> buf;
        size_t bits = 0;
        { BitWriter w(buf); net::state_write(w, &base, cur, &d); bits = w.bits(); }
        BitReader r(buf.data(), buf.size());
        net::PackedState out{};
        REQUIRE(net::state_read(r, &base, out));
        CHECK(std::memcmp(&out, &d.as_read, sizeof(out)) == 0);      // the sender knows to the bit what the receiver reads
        same_but_place(out, cur);
        if (what == 0) { bits_walk = std::max(bits_walk, bits); }
        if (what == 3 || i % 7 == 0) base = out;
    }
    CHECK(bits_walk <= net::kPfBits + 2 + 30 + 16);      // a step and a turn of the view: the mask, the place in millimetres, the yaw
    // no base: the whole state, to the bit
    {
        std::vector<uint8_t> buf;
        { BitWriter w(buf); net::state_write(w, nullptr, base, nullptr); }
        CHECK(buf.size() == sizeof(net::PackedState));
        BitReader r(buf.data(), buf.size());
        net::PackedState out{};
        REQUIRE(net::state_read(r, nullptr, out));
        CHECK(std::memcmp(&out, &base, sizeof(out)) == 0);
    }
}

TEST_CASE("the players' stream: a link that loses packets and acknowledgements never leaves the receiver wrong, and who stands costs a beat", "[netint]") {
    PsLink L;
    L.lose = 0.3f; L.lose_ack = 0.3f;
    net::PsView him;      // (not known: everybody is near - every state)
    Rng rng;
    net::PlayerState st[5];
    for (int k = 0; k < 5; ++k) { st[k].px = 1600.0f + 10.0f * float(k); st[k].py = 44.0f; st[k].pz = 500.0f; st[k].flags = net::kFlagGround; }
    net::PlayerFeed::Subject subj[5];
    double now = 1000.0;
    for (int tick = 0; tick < 900; ++tick, now += 33.3) {
        const bool moving = tick < 600;
        for (int k = 0; k < 5; ++k) {
            net::PlayerState& s = st[k];
            if (moving && k != 4) {      // (the fifth never moves)
                if (tick % 20 == 0) { s.vx = rng.in(-6.0f, 6.0f); s.vz = rng.in(-6.0f, 6.0f); s.wish_yaw = rng.in(0.0f, 6.0f); s.move = uint8_t(rng.next() & 31u); }
                s.px += s.vx * 0.0333f; s.pz += s.vz * 0.0333f; s.yaw += 0.02f; s.pitch = 0.3f * std::sin(float(tick) * 0.1f);
                if (rng.u01() < 0.02f) { ++s.shot_seq; s.health = uint8_t(rng.next() % 101u); }
                if (tick == 300 && k == 1) { s.px += 500.0f; s.flags |= net::kFlagTeleport; }
                if (tick == 301 && k == 1) s.flags = uint8_t(s.flags & ~net::kFlagTeleport);
            } else { s.vx = s.vz = 0.0f; s.move = 0; }
            subj[k] = net::PlayerFeed::Subject{ uint32_t(100 + k), uint32_t(now), net::pack_state(s), true };
        }
        L.tick(now, him, subj, 5);
    }
    for (int k = 0; k < 5; ++k) {
        const net::PlayerRx::Got* g = L.of(uint32_t(100 + k));
        REQUIRE(g);
        same_but_place(g->s, subj[k].s);
        CHECK_FALSE(g->thin);
    }
    CHECK(L.alive.size() == 5);
    // five players who stand: a beat ten times a second and nothing in it (two bytes of bits and the head)
    const size_t b0 = L.bytes, p0 = L.packets, s0 = L.states;
    L.lose = L.lose_ack = 0.0f;
    for (int tick = 0; tick < 300; ++tick, now += 33.3) {
        for (int k = 0; k < 5; ++k) subj[k].t = uint32_t(now);
        L.tick(now, him, subj, 5);
    }
    CHECK(L.states == s0);
    CHECK(L.packets - p0 <= 110);
    CHECK(double(L.bytes - b0) / 10.0 < 110.0);      // B/s for five players (it was 5 x 56 x 30 = 8400)
    // a newcomer under a slot somebody left: told whole, and the one who left is no longer among the living
    subj[2] = net::PlayerFeed::Subject{ 777u, uint32_t(now), ps_walker(5.0f, 1.0f, 5.0f, 1.0f, 0.0f), true };
    L.tick(now, him, subj, 5);
    REQUIRE(L.of(777u));
    CHECK(std::memcmp(&L.of(777u)->s, &subj[2].s, sizeof(net::PackedState)) == 0);
    CHECK(std::find(L.alive.begin(), L.alive.end(), 102u) == L.alive.end());
    CHECK(std::find(L.alive.begin(), L.alive.end(), 777u) != L.alive.end());
    // damaged bytes are refused, nothing is taken
    {
        std::vector<net::PlayerRx::Got> g; std::vector<uint32_t> a;
        const uint8_t junk[3] = { 0xFF, 0xFF, 0xFF };
        net::PlayerRx fresh;
        CHECK_FALSE(fresh.read(junk, sizeof(junk), 0, g, a));
        CHECK(g.empty());
    }
}

TEST_CASE("the players' states by how near: every state beside him, in his car, in his sights; fewer far off; the map's dot beyond what he sees", "[netint]") {
    // one player walks a straight line at 5 m/s for ten seconds at a distance from the receiver, who looks away
    auto run = [](float dist, float see, bool aimed, uint16_t car, int shot_at_tick, int* shot_went = nullptr) {
        PsLink L;
        net::PsView him;
        him.known = true; him.see = see; him.yaw = 3.14159265f; him.ride_key = car;      // (he looks toward +z; the walker is at -z)
        double now = 500.0;
        net::PlayerState s;
        s.px = 0.0f; s.py = 0.0f; s.pz = -dist; s.vx = 5.0f; s.flags = net::kFlagGround; s.wish_push = 1.0f; s.move = net::kMoveFwd; s.yaw = 1.5707963f; s.ride_key = car;
        for (int tick = 0; tick < 300; ++tick, now += 33.3333) {
            s.px = 5.0f * float(tick) * 0.0333333f;
            if (tick == shot_at_tick) ++s.shot_seq;
            if (aimed) { him.yaw = std::atan2(s.px - him.p[0], -(s.pz - him.p[2])); him.pitch = 0.0f; }
            const net::PlayerFeed::Subject subj{ 9u, uint32_t(now), net::pack_state(s), true };
            const uint64_t before = L.tx.stats().records;
            L.tick(now, him, &subj, 1);
            if (tick == shot_at_tick && shot_went) *shot_went = int(L.tx.stats().records - before);
        }
        return int(L.tx.stats().records);
    };
    const int near_n = run(40.0f, 1.0f, false, 0, -1);
    const int mid_n = run(200.0f, 1.0f, false, 0, -1);
    const int far_n = run(1000.0f, 1.0f, false, 0, -1);
    const int beyond_n = run(3000.0f, 1.0f, false, 0, -1);
    CHECK(near_n >= 295);                      // every state
    CHECK(mid_n <= 18); CHECK(mid_n >= 10);    // carried on by the receiver: told again every 0.7 s, right or not
    CHECK(far_n <= 18);
    CHECK(beyond_n <= 7); CHECK(beyond_n >= 3);      // one in two seconds: the map's dot
    // haze: he sees half as far - 1000 m is out of his sight
    CHECK(run(1000.0f, 0.5f, false, 0, -1) <= 7);
    // high in the air he sees three times as far - 3000 m is in it
    CHECK(run(3000.0f, 3.0f, false, 0, -1) >= 10);
    // in his sights at 1000 m, in the same car at 200 m: every state
    CHECK(run(1000.0f, 1.0f, true, 0, -1) >= 295);
    CHECK(run(200.0f, 1.0f, false, 31, -1) >= 295);
    // a shot is no movement: it goes with the very state it happened in, far off too
    int went = 0;
    run(1000.0f, 1.0f, false, 0, 155, &went);
    CHECK(went == 1);
    // the bands, with the 12 % a band is left by
    net::PsView him; him.known = true; him.yaw = 3.14159265f;
    CHECK(net::ps_band(him, ps_walker(0.0f, 0.0f, -79.0f, 0.0f, 0.0f), -1) == 0);
    CHECK(net::ps_band(him, ps_walker(0.0f, 0.0f, -85.0f, 0.0f, 0.0f), 0) == 0);
    CHECK(net::ps_band(him, ps_walker(0.0f, 0.0f, -85.0f, 0.0f, 0.0f), -1) == 1);
    CHECK(net::ps_band(him, ps_walker(0.0f, 0.0f, -120.0f, 0.0f, 30.0f), -1) == 0);      // (he comes at 30 m/s: near in a second and a half)
    CHECK(net::ps_band(him, ps_walker(0.0f, 0.0f, -1400.0f, 0.0f, 0.0f), -1) == 2);
    CHECK(net::ps_band(him, ps_walker(0.0f, 0.0f, -1600.0f, 0.0f, 0.0f), -1) == 3);
    // ... and the other way round: the receiver is in HIS sights (he looks toward +z, where the receiver is)
    CHECK(net::ps_band(him, ps_walker(0.0f, 0.0f, -200.0f, 0.0f, 0.0f, 3.14159265f), -1) == 0);
}

TEST_CASE("a player told seldom is carried on between two tellings: he never stands, and is where he is", "[netint]") {
    // the receiver's side as net.cpp has it: the told states and the carried-on ones go into the buffer the game reads
    auto run = [](bool circle, float lose, float* worst_out, float* least_step_out, bool kerbs = false) {
        PsLink L;
        L.lose = lose;
        net::PsView him; him.known = true; him.yaw = 3.14159265f;
        net::SnapBuffer buf;
        net::PsCarry carry;
        float worst = 0.0f, least_step = 1e9f;
        glm::vec3 last(0.0f); bool have_last = false;
        net::PlayerState s;
        s.flags = net::kFlagGround; s.move = net::kMoveFwd; s.wish_push = 1.0f;
        double now = 2000.0;
        for (int ms = 0; ms < 20000; ms += 11, now += 11.0) {
            const float t = float(ms) * 0.001f;
            if (circle) {      // (a circle of 40 m round a point 200 m off, at 5 m/s)
                const float a = t * 5.0f / 40.0f;
                s.px = 40.0f * std::sin(a); s.pz = -200.0f + 40.0f * std::cos(a); s.vx = 5.0f * std::cos(a); s.vz = -5.0f * std::sin(a);
            } else { s.px = 5.0f * t; s.pz = -200.0f; s.vx = 5.0f; s.vz = 0.0f; }
            if (kerbs) s.py = 0.3f * float(ms / 1500) - 1.2f * float(ms / 7000);      // (up a kerb every second and a half, off a ledge every seven - on the ground all the while, vy 0)
            if (ms % 33 < 11) {
                const net::PlayerFeed::Subject subj{ 9u, uint32_t(now), net::pack_state(s), true };
                L.tick(now, him, &subj, 1);
                for (const auto& g : L.got) {
                    net::ps_carry_told(carry, buf.snaps, g.t);
                    const net::PlayerState told = net::unpack_state(g.s);
                    if (buf.add(g.t, told, uint32_t(now))) { if (g.thin) buf.snaps.back().s.vy = told.vy; net::ps_carry_begin(carry, g.thin, g.t, told); }
                    CHECK(g.thin);
                }
            }
            uint32_t ct = 0; net::PlayerState cs;
            while (net::ps_carry_next(carry, uint32_t(now), 30u, ct, cs)) { buf.snaps.push_back({ ct, cs }); ++carry.n_syn; }
            const net::SnapBuffer::Sample o = buf.sample(uint32_t(now));
            if (!o.valid || ms < 1000) continue;
            const glm::vec3 p(o.s.px, o.s.py, o.s.pz);
            worst = std::max(worst, glm::distance(p, glm::vec3(s.px, s.py, s.pz)));
            if (have_last) least_step = std::min(least_step, glm::distance(p, last));
            last = p; have_last = true;
            for (size_t i = 1; i < buf.snaps.size(); ++i) REQUIRE(buf.snaps[i].t > buf.snaps[i - 1].t);      // in time order, always
        }
        *worst_out = worst; *least_step_out = least_step;
        return int(L.tx.stats().records);
    };
    float worst = 0.0f, least = 0.0f;
    const int n_line = run(false, 0.0f, &worst, &least);
    CHECK(n_line <= 32);                 // twenty seconds: every 0.7 s
    CHECK(worst < 0.08f);                // where he is
    CHECK(least > 0.03f);                // 5 m/s x 11 ms = 5.5 cm a sample: never a standing moment
    const int n_circle = run(true, 0.0f, &worst, &least);
    CHECK(n_circle <= 140);              // (every state would be 600)
    CHECK(worst < net::ps_tol(200.0f) + 0.35f);
    CHECK(least > 0.02f);
    // kerbs and a ledge: the height changes in a step while he is on the ground (vy 0) - the buffer makes a vertical velocity
    // of two states' heights for its own quarter second; carried on for a whole one he rose into the air or sank into the
    // ground (seen in the game, 2026-12-13: a 14 m jump). He is carried on by the velocity he was TOLD with.
    run(false, 0.0f, &worst, &least, true);
    CHECK(worst < 1.3f);                 // (the ledge itself, for a moment - never metres)
    // a fifth of the packets lost: later now and then, never off for good
    run(true, 0.2f, &worst, &least);
    CHECK(worst < 4.0f);
    // a told state that is older than what was carried on meanwhile takes their place
    {
        net::SnapBuffer buf; net::PsCarry carry;
        net::PlayerState s; s.vx = 5.0f;
        REQUIRE(buf.add(1000u, s, 1000u));
        net::ps_carry_begin(carry, true, 1000u, s);
        uint32_t ct = 0; net::PlayerState cs;
        while (net::ps_carry_next(carry, 1500u, 0u, ct, cs)) { buf.snaps.push_back({ ct, cs }); ++carry.n_syn; }
        CHECK(buf.snaps.size() == 6);
        CHECK(buf.snaps.back().s.px == Catch::Approx(2.5f));
        net::ps_carry_told(carry, buf.snaps, 1250u);
        CHECK(buf.snaps.back().t == 1200u);
        CHECK(buf.add(1250u, s, 1500u));
        // ... he stands: nothing is made up; and nobody is carried on for longer than kPsCarryMs
        net::PlayerState still;
        net::ps_carry_begin(carry, true, 3000u, still);
        CHECK_FALSE(net::ps_carry_next(carry, 9000u, 0u, ct, cs));
        net::ps_carry_begin(carry, true, 3000u, s);
        int n = 0;
        while (net::ps_carry_next(carry, 9000u, 0u, ct, cs)) ++n;
        CHECK(n == int(net::kPsCarryMs / net::kPsStepMs));
        // somebody told at every state is not carried on at all
        net::ps_carry_begin(carry, false, 3000u, s);
        CHECK_FALSE(net::ps_carry_next(carry, 9000u, 0u, ct, cs));
    }
}

TEST_CASE("haze and fog shrink how far a client is told; height still widens it", "[netint]") {
    // a clear day: 14 km - nothing shrinks
    CHECK(visibility_m(1.0f, 0.0f, 0.057f, 20.0f) > 12000.0f);
    CHECK(see_of_visibility(visibility_m(1.0f, 0.0017f, 0.057f, 25.0f)) == 1.0f);
    // the Fog type at the water's height: the fog volume at seven times its density - a few hundred metres
    const float fog = visibility_m(7.0f, 0.0017f * 7.0f, 0.057f, 0.0f);
    CHECK(fog > 150.0f); CHECK(fog < 350.0f);
    CHECK(see_of_visibility(fog) == kSeeMin);
    CHECK(see_of_visibility(600.0f) == Catch::Approx(0.6f));
    // thicker air never sees further
    float last = 1e9f;
    for (float k = 1.0f; k <= 8.0f; k += 0.5f) { const float v = visibility_m(k, 0.0017f * k, 0.057f, 5.0f); CHECK(v <= last); last = v; }
    // 400 m over the same fog: the volume has thinned to nothing, he sees three times as far again
    CHECK(see_of(400.0f, visibility_m(7.0f, 0.0017f * 7.0f, 0.057f, 400.0f)) == kSeeMax);
    CHECK(see_of(0.0f, fog) == kSeeMin);
    CHECK(see_of(0.0f, 1e9f) == 1.0f);
    // ... and what it does to what he is told: a car 700 m off is told on a clear day and not in the fog
    std::vector<Ent> ents{ car_at(3, glm::vec3(700.0f, 0.0f, 0.0f), 0.0f, 20.0f), person_at(4, glm::vec3(30.0f, 0.0f, 0.0f)) };
    for (int pass = 0; pass < 2; ++pass) {
        Link L;
        Viewer who = at(glm::vec3(0.0f, 1.7f, 0.0f));
        who.see = pass == 0 ? see_of(0.0f, 14000.0f) : see_of(0.0f, fog);
        for (uint32_t t = 1000; t < 3000; t += 100) L.tick(ents, who, t);
        std::vector<Shown> sh; L.rx.sample(3000.0, Cls::View, sh);
        CHECK((find(sh, 3) != nullptr) == (pass == 0));
        CHECK(find(sh, 4) != nullptr);
    }
}

TEST_CASE("the acceleration: a car that brakes to a stop or pulls away is carried on as it does, not told every step", "[netint]") {
    // the sum itself: braking from 20 m/s at 4 m/s2 it stops after 5 s and 50 m - and stays there
    Motion m; m.speed = 20.0f; m.accel = -4.0f;
    float way = 0.0f;
    CHECK(pace_at(m, 1.0f, &way) == Catch::Approx(16.0f)); CHECK(way == Catch::Approx(18.0f));
    m.accel = -12.0f;
    CHECK(pace_at(m, 1.0f, &way) == Catch::Approx(8.0f));
    CHECK(pace_at(m, 5.0f, &way) == Catch::Approx(0.0f).margin(1e-4)); CHECK(way == Catch::Approx(20.0f * 20.0f / 24.0f));
    CHECK(pace_at(m, 60.0f, &way) == Catch::Approx(0.0f).margin(1e-4)); CHECK(way == Catch::Approx(20.0f * 20.0f / 24.0f));      // never back the way it came
    // pulling away: for kAccelS, then at the pace it has got to
    m.speed = 0.0f; m.accel = 2.5f;
    CHECK(pace_at(m, 1.0f, &way) == Catch::Approx(2.5f)); CHECK(way == Catch::Approx(1.25f));
    CHECK(pace_at(m, 10.0f, &way) == Catch::Approx(2.5f * kAccelS));
    CHECK(way == Catch::Approx(0.5f * 2.5f * kAccelS * kAccelS + 2.5f * kAccelS * (10.0f - kAccelS)));
    glm::vec3 p; float y = 0.0f;
    m.yaw = 1.5707963f; m.pos = glm::vec3(0.0f);
    predict(m, 1.0f, p, y);
    CHECK(p.x == Catch::Approx(1.25f)); CHECK(std::abs(p.z) < 1e-3f);
    // the wire: 0.1 m/s2
    {
        Ent e = car_at(1, glm::vec3(10.0f, 0.0f, 10.0f), 0.3f, 12.0f);
        e.accel = -3.14f;
        const Origin O = origin_of(glm::vec3(0.0f), 1000.0f);
        CHECK(dequant(quant(e, O, 0), O).accel == Catch::Approx(-3.1f));
    }
    // what is an acceleration: five paces all rising or all falling; a pace that swells and ebbs is none
    {
        const float dt[5] = { 0.1f, 0.1f, 0.1f, 0.1f, 0.1f };
        const float brake[5] = { 20.0f, 19.7f, 19.4f, 19.1f, 18.8f }, noise[5] = { 42.6f, 46.8f, 44.4f, 42.9f, 44.0f }, even[5] = { 20.0f, 20.0f, 20.0f, 20.0f, 20.0f };
        const float creep[5] = { 20.0f, 20.03f, 20.06f, 20.09f, 20.12f };
        CHECK(view_accel(brake, dt, 5) == Catch::Approx(-3.0f).margin(0.01));
        CHECK(view_accel(noise, dt, 5) == 0.0f);
        CHECK(view_accel(even, dt, 5) == 0.0f);
        CHECK(view_accel(creep, dt, 5) == 0.0f);      // (0.3 m/s2: an even pace)
        CHECK(view_accel(brake, dt, 4) == 0.0f);
    }
    // a car 100 m from the client: 25 m/s, brakes at 3 m/s2 to a stop, stands, pulls away at 2.5 m/s2 to 15 m/s, drives on
    for (int pass = 0; pass < 2; ++pass) {      // (0: with the acceleration; 1: as protocol 57 - the pace alone)
        std::vector<npc::View> views(1);
        std::vector<ViewCut> cut;
        Link L;
        const Viewer who = at(glm::vec3(0.0f, 1.7f, 0.0f));
        float x = -150.0f, v = 25.0f, worst = 0.0f;
        std::vector<std::pair<int, float>> truth;      // (ms, x)
        for (int ms = 0; ms <= 26000; ms += 10) {
            const uint32_t t = 1000u + uint32_t(ms);
            const float sec = float(ms) * 0.001f;
            const float a = sec < 2.0f ? 0.0f : (v > 0.0f && sec < 12.0f) ? -3.0f : (sec >= 14.0f && v < 15.0f) ? 2.5f : 0.0f;
            v = std::max(0.0f, v + a * 0.01f); x += v * 0.01f;
            truth.push_back({ ms, x });
            if (ms % 100 == 0) {
                npc::View& w = views[0];
                w.id = 0; w.kind = npc::Kind::Car; w.pose = npc::Pose::Drive; w.yaw = 1.5707963f; w.speed = v;
                w.pos = glm::vec3(x, 0.0f, -100.0f);
                std::vector<Ent> ents;
                views_to_ents(views, t, cut, ents);
                REQUIRE(ents.size() == 1);
                if (pass == 1) { ents[0].accel = 0.0f; ents[0].speed = cut[0].paced ? cut[0].pace : ents[0].speed; }
                L.tick(ents, who, t);
            }
            L.rx.advance(double(t));
            std::vector<Shown> sh; L.rx.sample(double(t), Cls::View, sh);
            if (ms < 1000 || sh.empty()) continue;
            const int at_ms = ms - int(kDelayMs);
            worst = std::max(worst, std::abs(sh[0].pos.x - truth[size_t(at_ms / 10)].second));
            if (sec > 11.0f && sec < 13.5f && pass == 0) CHECK(std::abs(sh[0].speed) < 0.6f);      // it stands on the client too
        }
        INFO("pass " << pass << ": " << L.rep.stats().motions << " motions, worst " << worst << " m");
        CHECK(worst < 1.0f);
        if (pass == 0) CHECK(L.rep.stats().motions <= 30);
        else CHECK(L.rep.stats().motions >= 45);       // (what it was: told again and again while its pace changed)
    }
}

TEST_CASE("a game of another version on the network: said once in the log, on the screen while it is there", "[netint]") {
    net::VersionNotice n;
    CHECK(n.text(58, 10.0).empty());
    CHECK(n.seen(0xAB, 57, 10.0));               // the first beacon: the log says it
    CHECK_FALSE(n.seen(0xAB, 57, 10.5));         // ... and not again
    CHECK_FALSE(n.seen(0xAB, 57, 11.0));
    const std::string older = n.text(58, 11.2);
    CHECK(older.find("another version") != std::string::npos);
    CHECK(older.find("older") != std::string::npos);
    CHECK(n.showing(11.0 + net::kNoticeHoldS - 0.1));
    CHECK(n.text(58, 11.0 + net::kNoticeHoldS + 0.1).empty());      // its beacons stopped: the words go
    CHECK(n.seen(0xAB, 57, 60.0));               // it is back after a while: said again
    CHECK(n.seen(0xCD, 59, 60.2));               // another game
    CHECK(n.text(58, 60.3).find("newer") != std::string::npos);
    // the other side sees the same of this one: it is refused there in the same words
    net::VersionNotice other;
    CHECK(other.seen(0x01, 58, 5.0));
    CHECK(other.text(57, 5.1).find("newer") != std::string::npos);
}

TEST_CASE("a car the world shows evenly, lets stand and puts on by turns never leaps on a client", "[netint]") {
    // as seen in the game (2026-12-13): 19.4 m/s on average - half a second evenly, standing, a leap of 35 m, every 2.4 s
    std::vector<npc::View> views(1);
    std::vector<ViewCut> cut;
    Link L;
    const Viewer who = at(glm::vec3(0.0f, 1.7f, 0.0f));
    float worst_step = 0.0f, worst_off = 0.0f, back = 0.0f;
    glm::vec3 last(0.0f); bool have = false;
    float x = -400.0f;
    for (int ms = 0; ms <= 40000; ms += 10) {
        const uint32_t t = 1000u + uint32_t(ms);
        if (ms % 100 == 0) {
            const int ph = (ms / 100) % 24;
            if (ph == 0 && ms > 0) x += 35.0f;
            else if (ph >= 1 && ph <= 6) x += 1.94f;
            npc::View& v = views[0];
            v.id = 0; v.kind = npc::Kind::Car; v.pose = npc::Pose::Drive; v.yaw = 1.5707963f; v.speed = 19.4f;
            v.pos = glm::vec3(x, 0.0f, -400.0f);
            std::vector<Ent> ents;
            views_to_ents(views, t, cut, ents);
            L.tick(ents, who, t);
        }
        L.rx.advance(double(t));
        std::vector<Shown> sh; L.rx.sample(double(t), Cls::View, sh);
        if (ms < 4000 || sh.empty()) continue;
        if (have) { const float st = sh[0].pos.x - last.x; worst_step = std::max(worst_step, st); back = std::min(back, st); }
        last = sh[0].pos; have = true;
        worst_off = std::max(worst_off, std::abs(sh[0].pos.x - x));
    }
    CHECK(worst_step < 0.45f);                // (a quarter over its speed at most: 0.24 m a sample - never 35 m)
    CHECK(back > -0.05f);                     // never back
    CHECK(worst_off < 50.0f);                 // within a leap and a bit of where the world has it
}

TEST_CASE("a car the world puts on faster than its speed says is followed in a higher gear, never in leaps", "[netint]") {
    // traced in the game (VIBE_NET_TRACE_VIEW, car 471): 18.7 m/s by its speed - put on 30 m, standing a second, evenly for a
    // second (1.86 m a step), put on again: 24.6 m/s on average
    std::vector<npc::View> views(1);
    std::vector<ViewCut> cut;
    Link L;
    const Viewer who = at(glm::vec3(0.0f, 1.7f, 0.0f));
    float worst_step = 0.0f, worst_off = 0.0f, back = 0.0f, x = -600.0f;
    glm::vec3 last(0.0f); bool have = false;
    for (int ms = 0; ms <= 90000; ms += 10) {
        const uint32_t t = 1000u + uint32_t(ms);
        if (ms % 100 == 0) {
            const int ph = (ms / 100) % 19;
            if (ph == 0 && ms > 0) x += 30.0f;
            else if (ph >= 10) x += 1.86f;
            npc::View& v = views[0];
            v.id = 0; v.kind = npc::Kind::Car; v.pose = npc::Pose::Drive; v.yaw = 1.5707963f; v.speed = 18.71f;
            v.pos = glm::vec3(x, 0.0f, -600.0f);
            std::vector<Ent> ents;
            views_to_ents(views, t, cut, ents);
            L.tick(ents, who, t);
        }
        L.rx.advance(double(t));
        std::vector<Shown> sh; L.rx.sample(double(t), Cls::View, sh);
        if (ms < 4000 || sh.empty()) continue;
        if (have) { const float st = sh[0].pos.x - last.x; worst_step = std::max(worst_step, st); back = std::min(back, st); }
        last = sh[0].pos; have = true;
        worst_off = std::max(worst_off, std::abs(sh[0].pos.x - x));
    }
    CHECK(worst_step < 0.45f);                // (10 ms: 0.19 m at its speed, 0.37 in the highest gear - never 30 m)
    CHECK(back > -0.05f);
    CHECK(worst_off < 85.0f);
    CHECK(L.rep.stats().motions <= 40);       // 900 steps of the world
}

// ---------------------------------------------------------------------------------------------------------------
// the review of 2026-12-13
// ---------------------------------------------------------------------------------------------------------------
TEST_CASE("Live connections change generation on replacement, rejoin and host change", "[netint]") {
    net::ConnectionRoster roster;
    CHECK(roster.epoch(2)==0);
    roster.connected(2);
    roster.connected(3);
    const auto first=roster.epoch(2), other=roster.epoch(3);
    REQUIRE(first!=0);
    roster.connected(2);
    CHECK(roster.epoch(2)!=first);
    CHECK(roster.epoch(3)==other);
    auto generation=roster.serial();
    roster.disconnected(2);
    CHECK(roster.epoch(2)==0);
    CHECK(roster.serial()==generation);
    roster.connected(4);
    CHECK(roster.serial()!=generation);
    roster.clear();
    CHECK(roster.epoch(4)==0);
    roster.connected(3);
    CHECK(roster.epoch(3)!=other);
}

TEST_CASE("A stationary player rejoining survives a late ACK and a lost first snapshot", "[netint]") {
    net::PlayerFeed tx;
    net::PlayerRx rx;
    net::PlayerFeed::Subject subjects[]={{2,1000,ps_walker(10,4,2,0,0)}, {3,1000,ps_walker(4,4,2,0,0)}};
    std::vector<uint8_t> bytes;
    std::vector<net::PlayerRx::Got> got;
    std::vector<uint32_t> alive;
    auto send=[&](uint32_t t) {
        for (auto& s:subjects) s.t=t;
        REQUIRE(tx.build(t,t,{},subjects,2,false,0,bytes));
    };
    auto receive=[&](uint32_t t) {
        REQUIRE(rx.read(bytes.data(),bytes.size(),t,got,alive));
        REQUIRE(alive.size()==2);
    };
    send(1000); receive(1000);
    REQUIRE(got.size()==2);
    tx.acked(rx.ack());
    send(1500); receive(1500);
    CHECK(got.empty());
    REQUIRE(rx.latest(2));
    CHECK(rx.latest(2)->s.p[0]==10);
    CHECK_FALSE(rx.latest(4));
    tx.forget(2);
    tx.acked(rx.ack());
    send(1534); // lost
    send(1568); receive(1568);
    REQUIRE(got.size()==1);
    CHECK(got.front().id==2);
    CHECK(got.front().t==1568);
    tx.acked(rx.ack());
    send(2068); receive(2068);
    CHECK(got.empty());
    REQUIRE(rx.latest(2));
    CHECK(rx.latest(2)->t==1568);
    REQUIRE(rx.latest(3));
    CHECK(rx.latest(3)->t==1000);
}

TEST_CASE("Driver handover clears impact prediction and queued shots while retaining geometry and gameplay events", "[netint]") {
    net::CarBuffer b;
    b.centre_y=.4f; b.centre_z=-.1f;
    net::CarState car;
    car.flags=net::kCarDriven;
    REQUIRE(b.add(1000,car,1200));
    REQUIRE(b.add(2000,car,2200));
    b.last_impact_ms=2000;
    b.drift[0]=1; b.smooth.corr[2]=2; b.stall_ms=160;
    b.forget_sender();
    CHECK(b.snaps.empty());
    CHECK(b.carry_ms==float(net::kMaxExtrapolateMs));
    CHECK(b.last_impact_ms<0);
    CHECK(b.lag_ms==0);
    CHECK(b.drift[0]==0);
    CHECK(b.smooth.corr[2]==0);
    CHECK(b.stall_ms==0);
    CHECK(b.centre_y==.4f);
    CHECK(b.centre_z==-.1f);
    REQUIRE(b.add(40,car,42));
    net::EventGate gate;
    net::Event e{};
    e.kind=net::Event::Fire; e.from=2; e.t=120; e.seq=10;
    REQUIRE(gate.push(e));
    e.from=3;
    REQUIRE(gate.push(e));
    e.from=2; e.kind=net::Event::Leave;
    REQUIRE(gate.push(e));
    gate.forget(2);
    e.kind=net::Event::Fire; e.seq=1;
    REQUIRE(gate.push(e));
    std::vector<net::Event> out;
    gate.release([](uint32_t){return 150u;},out);
    REQUIRE(out.size()==3);
    CHECK(out[0].from==3);
    CHECK(out[1].kind==net::Event::Leave);
    CHECK(out[2].seq==1);
}

TEST_CASE("a client that joins anew is told everything again, also what stands still", "[netint]") {
    // who keeps something per client asks whether he came on a new connection
    net::JoinEpochs je;
    CHECK_FALSE(je.renewed(2u, 1u));      // the first time: nothing to forget
    CHECK_FALSE(je.renewed(2u, 1u));
    CHECK(je.renewed(2u, 2u));            // he came again
    CHECK_FALSE(je.renewed(2u, 2u));
    CHECK_FALSE(je.renewed(3u, 1u));      // somebody else
    je.forget(2u);
    CHECK_FALSE(je.renewed(2u, 5u));
    // ... and what that is for: a parked car and somebody standing, told and acknowledged; the client comes again with
    // nothing. With the host's old record of him he is told nothing (nothing changed); with a new one, all of it.
    std::vector<Ent> ents{ car_at(3, glm::vec3(40.0f, 0.0f, 0.0f)), person_at(4, glm::vec3(10.0f, 0.0f, 5.0f)) };
    const Viewer who = at(glm::vec3(0.0f, 1.7f, 0.0f));
    Link L;
    for (uint32_t t = 1000; t < 2000; t += 100) L.tick(ents, who, t);
    std::vector<Shown> sh; L.rx.sample(2000.0, Cls::View, sh);
    REQUIRE(sh.size() == 2);
    L.rx.clear();                                           // the client's side begins anew ...
    for (uint32_t t = 2000; t < 4000; t += 100) L.tick(ents, who, t);
    L.rx.sample(4000.0, Cls::View, sh);
    CHECK(sh.empty());                                      // ... and the host's old record says he has it all: the fault
    L.rep = ClientRep();                                    // the record begins anew too (server_world.cpp, on `renewed`)
    for (uint32_t t = 4000; t < 5000; t += 100) L.tick(ents, who, t);
    L.rx.sample(5000.0, Cls::View, sh);
    CHECK(sh.size() == 2);
}

TEST_CASE("a driven car told seldom is carried on as long as its states are apart", "[netint]") {
    // 30 m/s, a state every 480 ms (beyond 1.2 km): it never stands between two of them
    for (int pass = 0; pass < 2; ++pass) {
        net::CarBuffer buf;
        float least = 1e9f, worst = 0.0f, last = 0.0f; bool have = false;
        const double gap = pass == 0 ? 480.0 : 33.0;
        double next = 1000.0;
        for (double now = 1000.0; now < 9000.0; now += 10.0) {
            if (now >= next) {
                net::CarState s; s.car = 1; s.key = 77; s.flags = net::kCarDriven;
                s.p[0] = float(30.0 * (now - 1000.0) * 0.001); s.v[0] = 30.0f; s.q[3] = 1.0f;
                REQUIRE(buf.add(now, s, now));
                next += gap;
            }
            const net::CarBuffer::Sample o = buf.sample(now);
            if (!o.valid || now < 2500.0) continue;
            if (have) least = std::min(least, o.s.p[0] - last);
            last = o.s.p[0]; have = true;
            worst = std::max(worst, std::abs(o.s.p[0] - float(30.0 * (now - 1000.0) * 0.001)));
        }
        CHECK(least > 0.25f);      // 30 m/s x 10 ms = 0.3 m a sample: never a standing moment
        CHECK(worst < 0.05f);
        // the stream stops (its driver is gone): it does not drive on for ever - as far as its states were apart, then it stands
        const float end = buf.sample(9000.0 + 60000.0).s.p[0];
        CHECK(end - last < 30.0f * (pass == 0 ? 0.70f : 0.26f) + 15.0f);
        if (pass == 1) CHECK(buf.carry_ms == float(net::kMaxExtrapolateMs));      // every state: a quarter of a second, as before
    }
}

TEST_CASE("the review's small ones: the cut flag survives a lost packet, a car's look is told, no empty packet, two old games, an event without a place", "[netint]") {
    // a car is put 6 m away (a change that is no movement) and the packet that says so is lost: the next one still says "no sliding"
    {
        Link L;
        const Viewer who = at(glm::vec3(0.0f, 1.7f, 0.0f));
        std::vector<Ent> ents{ car_at(3, glm::vec3(40.0f, 0.0f, 0.0f)) };
        ents[0].cut_ms = 500;
        for (uint32_t t = 1000; t < 2000; t += 100) { L.tick(ents, who, t); L.rx.advance(double(t)); }
        ents[0].pos = ents[0].at = glm::vec3(40.0f, 0.0f, 6.0f); ents[0].cut_ms = 2000;
        L.lose = 1.0f; L.tick(ents, who, 2000); L.rx.advance(2000.0);
        L.lose = 0.0f;
        uint32_t t = 2100;
        std::vector<Shown> sh;
        for (; t < 3000; t += 100) {
            L.rx.advance(double(t));
            L.tick(ents, who, t);
            L.rx.sample(double(t) + 5.0, Cls::View, sh);
            REQUIRE(sh.size() == 1);
            // (never somewhere in between: where it was, or where it was put)
            const float z = sh[0].pos.z;
            CHECK((z < 0.05f || z > 5.95f));
        }
        CHECK(sh[0].pos.z > 5.95f);
    }
    // a parked car that switches its lights on, a tipper that raises its body: not "as it stood"
    {
        net::CarInterest ci;
        const float p[3] = { 10.0f, 0.0f, 10.0f }; const int16_t q[4] = { 0, 0, 0, 32767 };
        uint8_t look[net::kCarLookBytes];
        net::car_look_bytes(p, q, 0, 0, look);
        double now = 0.0;
        for (int i = 0; i < 4; ++i, now += 1000.0) ci.pass(2u, 77, 2000.0f, look, sizeof(look), false, false, now);
        CHECK_FALSE(ci.pass(2u, 77, 2000.0f, look, sizeof(look), false, false, now));               // as it stood: every five seconds
        net::car_look_bytes(p, q, net::kCarLights, 0, look);
        CHECK(ci.pass(2u, 77, 2000.0f, look, sizeof(look), false, false, now + 100.0));             // its lights went on
        net::car_look_bytes(p, q, net::kCarLights, 3, look);
        CHECK(ci.pass(2u, 77, 2000.0f, look, sizeof(look), false, false, now + 2200.0));            // its body went up
    }
    // a rate so low that no record fits: what goes is a beat, and the client reads it (Link::tick requires it)
    {
        Link L;
        const Viewer who = at(glm::vec3(0.0f, 1.7f, 0.0f));
        std::vector<Ent> ents;
        for (uint16_t i = 0; i < 20; ++i) ents.push_back(car_at(i, glm::vec3(20.0f + float(i), 0.0f, 0.0f), 0.0f, 5.0f));
        for (uint32_t t = 1000; t < 1500; t += 100) L.tick(ents, who, t, 16);
        CHECK(L.packets > 0);
        CHECK(L.largest <= 8);              // (the beat)
        for (uint32_t t = 1500; t < 3000; t += 100) L.tick(ents, who, t);
        std::vector<Shown> sh; L.rx.sample(3000.0, Cls::View, sh);
        CHECK(sh.size() == 20);
    }
    // two games of another version on the network: each is said once, not at every beacon by turns
    {
        net::VersionNotice n;
        CHECK(n.seen(0xA, 57, 1.0)); CHECK(n.seen(0xB, 56, 1.1));
        for (double t = 1.5; t < 20.0; t += 0.5) { CHECK_FALSE(n.seen(0xA, 57, t)); CHECK_FALSE(n.seen(0xB, 56, t + 0.1)); }
        CHECK_FALSE(n.text(58, 20.0).empty());
    }
    // an event that carries no place is far from nobody
    {
        const float none[3] = { 0.0f, 0.0f, 0.0f }, voice[3] = { 0.3f, 0.5f, 0.2f }, there[3] = { 5000.0f, 40.0f, 100.0f }, here[3] = { 100.0f, 40.0f, 100.0f };
        const float bad[3] = { std::nanf(""), 0.0f, 0.0f };
        CHECK_FALSE(net::event_has_place(none)); CHECK_FALSE(net::event_has_place(voice)); CHECK_FALSE(net::event_has_place(bad));
        CHECK(net::event_has_place(there));
        CHECK((net::event_has_place(there) && net::event_is_far(there, 0.0f, 0.0f, 0.0f)));
        CHECK_FALSE((net::event_has_place(here) && net::event_is_far(here, 0.0f, 0.0f, 0.0f)));
        CHECK_FALSE((net::event_has_place(none) && net::event_is_far(none, 9000.0f, 0.0f, 0.0f)));      // (it was: far from him, not told)
    }
}

namespace {
net::CarState road_sample(float t, float speed, float accel) {
    net::CarState s;
    s.flags = uint8_t(0xf0 | net::kCarDriven | (accel < 0 ? net::kCarBrake : 0));
    s.key = 173;
    s.p[0] = 1200.f + t * (speed + .5f * accel * t);
    s.v[0] = speed + accel * t;
    return s;
}
}

TEST_CASE("Driver prediction keeps braking bumpers apart under jitter and dropped updates", "[netint][prediction]") {
    // At 30 Hz, delay the wire by 50-160 ms, jitter it and lose every fifth packet.
    // Probe two longitudinal gaps against truth: a 4 cm miss ahead and a 6 cm
    // overlap behind. Projecting the braking car too far forward gets both wrong.
    for (int delay : {50,100,160}) {
        net::CarBuffer b;
        int packet = 0, count = 0, false_hit = 0, missed = 0, old_false = 0, old_missed = 0;
        double total = 0, old_total = 0;
        for (int now = 0; now <= 2400; now += 10) {
            while (packet*1000./30 + delay + (packet*7)%17 <= now) {
                const double t = packet*1000./30;
                if (++packet % 5 == 0) continue;
                auto state = road_sample(float(t*.001), 30, -10);
                REQUIRE(b.add(t, net::unpack_car(net::pack_car(state)), now));
            }
            const auto o = b.present(now,10);
            if (now < 500) continue;
            REQUIRE(o.valid);
            REQUIRE(b.contact_current(now,0));
            const auto& last = b.snaps.back();
            const auto truth = road_sample(float(now*.001), 30, -10);
            const float dx = o.s.p[0] - truth.p[0];
            const float old_dx = last.s.p[0] + last.s.v[0]*float((now-last.t)*.001) - truth.p[0];
            total += std::abs(dx);
            old_total += std::abs(old_dx);
            false_hit += dx >= .04f;
            missed += dx > .06f;
            old_false += old_dx >= .04f;
            old_missed += old_dx > .06f;
            CHECK(std::abs(o.s.v[0] - truth.v[0]) < .35f);
            ++count;
        }
        CAPTURE(delay, count, old_total, total, old_false, old_missed);
        CHECK(old_false > 0);
        CHECK(old_missed > 0);
        CHECK(false_hit == 0);
        CHECK(missed == 0);
        CHECK(total < .15*old_total);
        std::printf("[prediction] %d ms, %d samples: mean braking error %.2f -> %.2f cm, false contacts %d -> %d\n",
            delay,count,100.*old_total/count,100.*total/count,old_false,false_hit);
    }
}

TEST_CASE("Carried motion respects steering, spin, flight, impacts and stops", "[netint][prediction]") {
    net::CarBuffer b;
    auto a = road_sample(0,20,0), s = road_sample(.05f,20,0);
    SECTION("a turn tightens while the driver steers in") {
        a.steer = .08f; s.steer = .16f;
        a.w[1] = .2f; s.w[1] = .3f;
        s.v[0] = 20*std::cos(.0125f); s.v[2] = -20*std::sin(.0125f);
        REQUIRE(b.add(0,a,120));
        REQUIRE(b.add(50,s,170));
        const auto p = b.sample(150).s;
        CHECK(p.w[1] == Catch::Approx(.5f));
        CHECK(p.q[1] == Catch::Approx(std::sin(.02f)));
        CHECK(p.v[2] == Catch::Approx(-20*std::sin(.0525f)).margin(.001));
        CHECK(p.p[2] < -.05f);
    }
    SECTION("a spinning chassis cannot sweep sideways into an adjacent car") {
        a.w[1] = s.w[1] = 4;
        s.w[2] = 3;
        REQUIRE(b.add(0,a,0));
        REQUIRE(b.add(50,s,50));
        const auto p = b.sample(200).s;
        CHECK(p.p[2] == 0);
        CHECK(p.p[1] == 0);
        CHECK(p.p[0] == Catch::Approx(1204.f));
    }
    SECTION("airborne pitch does not bend the flight path") {
        a.flags = s.flags = net::kCarDriven;
        a.v[1] = 3; s.v[1] = 2.5f; s.p[1] = .1375f; s.w[2] = 4;
        REQUIRE(b.add(0,a,0));
        REQUIRE(b.add(50,s,50));
        CHECK(b.sample(150).s.p[1] == Catch::Approx(.3375f));
    }
    SECTION("braking cannot put a stopped car into reverse") {
        REQUIRE(b.add(0,road_sample(0,1,-10),20));
        REQUIRE(b.add(50,road_sample(.05f,1,-10),70));
        CHECK(b.sample(235).s.p[0] == Catch::Approx(1200.05f).margin(.0002));
        CHECK(b.sample(235).s.v[0] == 0);
    }
    SECTION("accelerating, applying and releasing the brake") {
        REQUIRE(b.add(0,road_sample(0,10,6),0));
        REQUIRE(b.add(50,road_sample(.05f,10,6),50));
        CHECK(b.sample(200).s.v[0] == Catch::Approx(11.2f));
        s = road_sample(.1f,10,6);
        s.flags |= net::kCarBrake;
        REQUIRE(b.add(100,s,100));
        CHECK(b.sample(200).s.v[0] == s.v[0]);
        s.flags &= ~net::kCarBrake; s.p[0] += .52f; s.v[0] -= .5f;
        REQUIRE(b.add(150,s,150));
        CHECK(b.sample(250).s.v[0] == s.v[0]);
    }
    SECTION("a delayed lane correction cannot leave a contact a metre behind") {
        REQUIRE(b.add(0,a,0));
        b.present(0,0);
        s.p[2] = 1.f;
        REQUIRE(b.add(50,s,50));
        const auto o = b.present(50,50);
        CHECK(std::abs(o.s.p[2]-s.p[2]) <= .061f);
        CHECK(std::abs(o.s.p[2]-b.smooth.shown_p[2]) < .001f);
    }
    SECTION("impulses and resets do not become acceleration") {
        s.v[0] = -10;
        REQUIRE(b.add(0,a,0));
        REQUIRE(b.add(50,s,50));
        CHECK(b.sample(150).s.v[0] == -10);
        b.present(150,10);
        a.flags |= net::kCarTeleport;
        a.p[0] += 2;
        REQUIRE(b.add(155,a,155));
        CHECK(b.present(155,5).s.p[0] == a.p[0]);
        b.forget_sender();
        CHECK_FALSE(b.contact_current(160,0));
        REQUIRE(b.add(170,s,170));
        CHECK(b.sample(220).s.v[0] == -10);
    }
}

TEST_CASE("Only fresh moving drivers can hit a car, even when visual prediction runs longer", "[netint][prediction]") {
    net::CarBuffer b;
    REQUIRE(b.add(0,road_sample(0,20,0),0));
    REQUIRE(b.add(480,road_sample(.48f,20,0),480));
    CHECK(b.sample(800).s.v[0] > 0);
    CHECK(b.contact_current(720,.1));
    CHECK_FALSE(b.contact_current(800,.1));
    CHECK_FALSE(b.contact_current(540,.3));
    CHECK_FALSE(b.add(460,road_sample(.46f,20,0),810));
    CHECK_FALSE(b.contact_current(810,.1));
    REQUIRE(b.add(820,road_sample(.82f,20,0),840));
    CHECK(b.contact_current(860,.02));
    REQUIRE(b.add(900,road_sample(.9f,0,0),900));
    CHECK(b.contact_current(1900,1));
}

TEST_CASE("A shared frame hitch cannot advance a remote bumper for unsimulated ticks","[netint][prediction]") {
    net::CarBuffer b;
    REQUIRE(b.add(1000,road_sample(0,18,0),1060));
    const auto start=b.present(1070,10).s;
    const auto held=b.present(1307,237).s;
    CHECK(held.p[0]-start.p[0]==Catch::Approx(.90f).margin(.005));
    CHECK_FALSE(b.contact_current(1120,.237));
    CHECK(b.present(1317,10).s.p[0]-held.p[0]==Catch::Approx(.18f).margin(.005));
    REQUIRE(b.add(1318,road_sample(.131f,18,0),1320));
    b.present(1320,3);
    CHECK(b.contact_current(1320,.002));
    // When the peer has continued sending, the same local stall
    // must not delay a newly arrived pose.
    net::CarBuffer moving;
    REQUIRE(moving.add(1000,road_sample(0,18,0),1060));
    moving.present(1070,10);
    REQUIRE(moving.add(1260,road_sample(.26f,18,0),1307));
    CHECK(moving.present(1307,237).s.p[0]==Catch::Approx(1205.526f).margin(.01));
    CHECK(moving.contact_current(1307,.047));
}

TEST_CASE("A short packet interval on approach retains the acceleration estimate","[netint][prediction]") {
    double sum=0,peak=0;
    int count=0;
    for (float a:{-8.f,9.f}) for (int seed=0;seed<8;++seed) {
        Rng rng; rng.s+=unsigned(523*seed);
        net::CarBuffer buffer;
        double now=0;
        int previous=0;
        for (int tick=0;tick<300;) {
            const double ms=tick*(1000./120.);
            if (rng.next()%100>=8) {
                now=ms+55+(rng.next()%15);
                const auto state=net::unpack_car(net::pack_car(road_sample(float(ms*.001),30,a)));
                REQUIRE(buffer.add(ms,state,now));
                if (tick>5 && tick-previous==1) {
                    const auto predicted=buffer.sample(now).s;
                    const float error=std::abs(predicted.p[0]-road_sample(float(now*.001),30,a).p[0]);
                    sum+=error; peak=std::max(peak,double(error)); ++count;
                }
                previous=tick;
            }
            tick+=tick%4 ? 3:1;
        }
    }
    REQUIRE(count>800);
    std::printf("[approach] consecutive physics ticks %d mean %.3f cm peak %.3f cm\n",count,sum*100/count,peak*100);
    CHECK(sum/count<.005);
    CHECK(peak<.02);
}

TEST_CASE("A driver sends early on converging paths and releases a cancelled turn", "[netint][prediction]") {
    CHECK(net::approaching_driver(0,30,0,-23));
    CHECK(net::approaching_driver(18,18,-16,-16));
    CHECK_FALSE(net::approaching_driver(0,30,0,23));
    CHECK_FALSE(net::approaching_driver(20,30,0,-23));
    auto a=road_sample(0,20,0),b=road_sample(.05f,20,0);
    b.v[0]=19.8f;
    b.flags |= net::kCarBrake;
    auto m=net::CarMotion::estimate(a,b,.05f);
    CHECK(m.acceleration < -4.5f);
    b=road_sample(.05f,20,0);
    a.steer=.09f; b.steer=-.06f;
    a.w[1]=.20f; b.w[1]=.05f;
    b.v[2]=-.12f;
    m=net::CarMotion::estimate(a,b,.05f);
    REQUIRE(m.yaw_accel<0);
    m.advance(b,.18f);
    CHECK(b.v[2]<-.11f);
    CHECK(b.v[2]>-.22f);
}

TEST_CASE("Car clock removes independent frame waits on the two paths", "[netint][prediction]") {
    net::CarClock clock;
    constexpr double fallback=3940;
    // Offset 4000 ms, 60 ms each way. The first reply waits 8 ms,
    // the second probe waits 16 ms. Neither round trip is clean.
    REQUIRE(clock.due(1000));
    REQUIRE(clock.accept(1000,5060,1128,fallback));
    CHECK(clock.at(1128,fallback)==5124);
    REQUIRE(clock.due(1400));
    REQUIRE(clock.accept(1400,5476,1536,fallback));
    CHECK(clock.at(1536,fallback)==5536);
    // Preserve fractional send time even with an integer echo token.
    REQUIRE(clock.due(1800.75));
    REQUIRE(clock.accept(1800,5860,1919.25,fallback));
    CHECK(clock.at(1919.25,fallback)==5919.25);
    // The minimum must age out when the base path changes.
    for (unsigned i=0;i<net::CarClock::capacity+8;++i) {
        const unsigned t=3000+1000*i;
        REQUIRE(clock.due(t));
        REQUIRE(clock.accept(t,t+4070,t+130,fallback));
    }
    CHECK(clock.at(28000,fallback)==32005);
}

TEST_CASE("Car clock preserves slow echoes and limits the influence of a single early frame", "[netint][prediction]") {
    net::CarClock clock;
    REQUIRE(clock.due(1000));
    CHECK_FALSE(clock.due(1400));
    REQUIRE(clock.accept(1000,5225,1450,4000));
    CHECK(clock.at(1450,4000)==5450);
    REQUIRE(clock.due(1500));
    CHECK_FALSE(clock.accept(1500,5750,2001,4000));
    // Both directions have a 55 ms base and independent queue waits.
    // One timestamp precedes the normal service window by 5 ms.
    for (unsigned i=0; i<net::CarClock::capacity; ++i) {
        const unsigned t=3000+i*200;
        const unsigned out=i==22 ? 50 : 55+i%5;
        const unsigned back=55+(i+2)%5;
        REQUIRE(clock.due(t));
        REQUIRE(clock.accept(t,t+4000+out,t+out+back,4000));
    }
    CHECK(std::abs(clock.at(9500,4000)-13500)<1.);
    CHECK_FALSE(clock.due(9800));
}

TEST_CASE("Car clocks measure both application queues and reject late echoes", "[netint][prediction]") {
    net::CarClock clock;
    // The host runs 4 s ahead. Snapshot time alone misses a 60 ms
    // outbound queue, so the two drivers disagree by 1.8 m at 30 m/s.
    constexpr double fallback=3940;
    CHECK(clock.at(1000,fallback)==4940);
    REQUIRE(clock.due(1000));
    CHECK_FALSE(clock.accept(999,5060,1120,fallback));
    REQUIRE(clock.accept(1000,5060,1120,fallback));
    CHECK(clock.at(1120,fallback)==5120);
    CHECK_FALSE(clock.accept(1000,5060,1130,fallback));
    CHECK_FALSE(clock.due(1300));
    REQUIRE(clock.due(1400));
    REQUIRE(clock.accept(1400,5460,1650,fallback)); // stalled receive frame
    CHECK(clock.at(1650,fallback)==5650);
    REQUIRE(clock.due(1800));
    CHECK_FALSE(clock.due(2200));
    REQUIRE(clock.due(2310));
    CHECK_FALSE(clock.accept(1800,5860,2320,fallback));
    CHECK_FALSE(clock.accept(2310,7210,2430,fallback));
    CHECK(clock.at(2400,fallback)==6400);
    CHECK(clock.at(7800,fallback)==11740);
    REQUIRE(clock.due(7900));
    REQUIRE(clock.accept(7900,11960,8020,fallback));
    CHECK(clock.at(8020,fallback)==12020);
}


#include "engine/net/crash_sync.h"
#include "engine/car_reconcile.h"

TEST_CASE("Converging driver queues produce exactly one decision at every adjacent bumper","[authority][netint][pileup]") {
    // At 500 ms all gaps close together. Delayed arrival order must not
    // cause a duplicate impulse or mask the striker at the other end.
    for (int cars:{10,20,30}) for (int lag:{0,55,125,250}) for (int loss:{0,10,20}) {
        CAPTURE(cars,lag,loss);
        net::CrashAuthority host;
        struct Packet { double receive,stamp; int id; net::CarState car; };
        std::vector<Packet> wire;
        Rng rng; rng.s+=unsigned(lag+loss*71+cars*37);
        for (int t=0;t<=1000;t+=25) for (int i=0;i<cars;++i) {
            if (int(rng.next()%100)<loss) continue;
            net::CarState s;
            s.key=uint16_t(101+i); s.car=uint8_t(i); s.flags=net::kCarDriven;
            s.v[2]=1.5f*(cars-i);
            s.p[2]=4.f*i+(t-500)*.001f*s.v[2];
            const int delay=(i%2 ? lag:lag/2)+int(rng.next()%23);
            wire.push_back({double(t+delay),double(t),i+1,net::unpack_car(net::pack_car(s))});
        }
        std::sort(wire.begin(),wire.end(),[](auto& a,auto& b){return a.receive<b.receive;});
        std::vector<int> hits(cars-1);
        for (const auto& p:wire) {
            host.record(p.id,p.stamp,p.car,p.receive);
            host.geometry(p.car.key,{p.id%5==0 ? 9000.f:1500.f,1,2,0,0,1.5f});
            host.update(p.receive,[&](const net::CrashDecision& d) {
                if (d.closing<=0) return;
                REQUIRE(d.valid());
                const auto lo=std::min(d.driver[0],d.driver[1]), hi=std::max(d.driver[0],d.driver[1]);
                REQUIRE(hi==lo+1);
                REQUIRE(hi<=unsigned(cars));
                REQUIRE(++hits.at(lo-1)==1);
                REQUIRE(d.stamp>=490);
                REQUIRE(d.stamp<=510);
            });
        }
        for (const auto count:hits) REQUIRE(count==1);
    }
}

TEST_CASE("Host validates drivers at shared time under jitter, packet loss and near misses","[netint][authority]") {
    int crashes=0, passes=0;
    for (int delay=0;delay<=250;delay+=25) for (int loss:{0,5,10,20}) {
        for (int scene=0;scene<5;++scene) {
            CAPTURE(delay,loss,scene);
            net::CrashAuthority host;
            const bool impact=scene==0 || scene==1;
            const float dx=scene==1 ? .75f:scene==2 ? 2.08f:0.f;
            const float dy=scene==3 ? 2.f:0.f;
            struct Delivery { double when, sent; int driver; net::CarState state; };
            std::vector<Delivery> packet;
            Rng rng; rng.s+=unsigned(delay*777+loss*33+scene);
            for (int t=0;t<=1000;t+=25) for (int i=0;i<2;++i) {
                if (int(rng.next()%100)<loss) continue;
                net::CarState s;
                s.key=uint16_t(30+i); s.car=uint8_t(i); s.flags=net::kCarDriven;
                s.v[2]=i ? -30.f:40.f;
                s.p[0]=i ? dx:0; s.p[1]=i ? dy:0;
                s.p[2]=(i ? 2.f:-2.f)+s.v[2]*(t-500)*.001f;
                if (scene==4) {
                    s.v[2]=40;
                    s.p[2]=40.f*t*.001f+(i ? 4.12f:0);
                }
                double latency=std::max(0.,double(i ? delay:delay/3)+int(rng.next()%25)-12.);
                packet.push_back({t+latency,double(t),i+1,net::unpack_car(net::pack_car(s))});
            }
            std::sort(packet.begin(),packet.end(),[](auto& a,auto& b){return a.when<b.when;});
            int hits=0, clear=0;
            uint32_t last=0;
            for (auto& p:packet) {
                host.record(p.driver,p.sent,p.state,p.when);
                host.geometry(30,{1500,1,2,0,0,1.5f});
                host.geometry(31,{9000,1,2,0,0,1.65f});
                host.update(p.when,[&](const net::CrashDecision& d) {
                    REQUIRE(d.valid());
                    REQUIRE(d.sequence>last); last=d.sequence;
                    if (!d.closing) { ++clear; return; }
                    ++hits;
                    REQUIRE(d.stamp>=498);
                    REQUIRE(d.stamp<=501);
                    REQUIRE(std::abs(d.closing-70)<.1f);
                    REQUIRE(d.energy>0);
                    REQUIRE(d.energy<.5f*(1500*40*40+9000*30*30));
                    if (scene==1) REQUIRE(std::abs(d.yaw[0])+std::abs(d.yaw[1])>.1f);
                });
            }
            REQUIRE(hits==int(impact));
            if (scene==2 || scene==4) REQUIRE(clear>0);
            if (impact) ++crashes; else ++passes;
        }
    }
    REQUIRE(crashes==88);
    REQUIRE(passes==132);
}

TEST_CASE("Replaying a disputed hit replaces only its contact increments once","[netint][authority]") {
    for (bool reject:{false,true}) {
        CarReconcile history;
        glm::vec2 speed(15,0),shift(0);
        float yaw=0;
        for (int i=0;i<70;++i) {
            if (i<4) {
                history.record({-.5f,0},.025f);
                speed.x-=.5f;
                yaw+=.025f;
            }
            if (i==6) speed.y-=3; // a second car hits the side
            if (i==10) {
                REQUIRE_FALSE(history.confirm(1,.17f,{0,0},0,true));
                REQUIRE(history.confirm(2,reject ? .02f:.1f,{-2.5f,0},.2f,reject));
                REQUIRE_FALSE(history.confirm(2,.1f,{-5,0},-.5f,false));
            }
            auto c=history.step(.01f);
            REQUIRE(glm::length(c.shift)<=.02001f);
            REQUIRE(glm::length(c.dv)<=.481f);
            speed+=c.dv; shift+=c.shift; yaw+=c.yaw;
        }
        REQUIRE(speed.y==Catch::Approx(-3));
        REQUIRE(speed.x==Catch::Approx(reject ? 14.5:12.5).margin(.002));
        REQUIRE(yaw==Catch::Approx(reject ? 0:.2).margin(.002));
        REQUIRE(glm::length(shift)<=.201f);
        REQUIRE_FALSE(history.confirm(5,1.f,{0,0},0,true));
    }
}

TEST_CASE("Stale, impossible and disconnected cars cannot authorize a collision","[netint][authority]") {
    net::CrashAuthority host;
    for (int i=0;i<3;++i) {
        net::CarState s;
        s.flags=net::kCarDriven; s.key=2; s.v[2]=20.f;
        s.p[2]=float(i-1);
        host.record(2,50*i,s,50*i);
        host.geometry(2,{1000,1,2,0,0,2});
        s.key=3; s.v[2]=0; s.p[2]=i ? 4.f:50.f;
        host.record(3,50*i,s,50*i);
        host.geometry(3,{1000,1,2,0,0,2});
        if (i==1) host.forget(3);
        host.update(i*50,[](const auto&){FAIL("spurious contact");});
    }
    net::CrashDecision d;
    d.driver[0]=1; d.driver[1]=2; d.sequence=5; d.key[0]=1; d.key[1]=2;
    REQUIRE(d.valid());
    d.impulse[0]=1200;
    REQUIRE_FALSE(d.valid());
    d.closing=1; d.normal[0]=1;
    REQUIRE(d.valid());
    d.driver[1]=1;
    REQUIRE_FALSE(d.valid());
}


TEST_CASE("A three-driver squeeze confirms both contacts once, irrespective of arrival order","[netint][authority]") {
    net::CrashAuthority host;
    int hits[4][4]{};
    for (int i=0;i<12;++i) {
        for (int driver:{2,3,1}) {
            net::CarState s;
            s.flags=net::kCarDriven; s.key=uint16_t(100+driver);
            s.p[2]=(driver-2)*std::max(3.92f,4.4f-.2f*i);
            s.v[2]=i<3 ? (2-driver)*10.f:0.f;
            const double t=20*i;
            host.record(driver,t,s,t+55);
            host.geometry(s.key,{driver==3 ? 12000.f:1500.f,1,2,0,0,1.5f});
            host.update(t+55,[&](const net::CrashDecision& d) {
                if (!d.closing) return;
                REQUIRE(d.driver[0]<=3); REQUIRE(d.driver[1]<=3);
                ++hits[std::min(d.driver[0],d.driver[1])][std::max(d.driver[0],d.driver[1])];
                REQUIRE(d.impulse[1]*(float(d.driver[1])-float(d.driver[0]))>0);
            });
        }
    }
    REQUIRE(hits[1][2]==1);
    REQUIRE(hits[2][3]==1);
    REQUIRE(hits[1][3]==0);
}

TEST_CASE("Timing confidence falls under variable delay and recovers after a clean sequence","[netint][authority]") {
    net::CarBuffer b;
    net::CarState s;
    s.key=1; s.flags=net::kCarDriven;
    for (int i=0;i<50;++i) {
        const double t=40.*i;
        REQUIRE(b.add(t,s,t+(i<12 && i%2 ? 110.:30.)));
        if (i==11) {
            REQUIRE(b.confidence(150)<.6f);
            REQUIRE_FALSE(b.add(t-10,s,t+1000));
        }
    }
    REQUIRE(b.confidence(150)==Catch::Approx(1));
}


#include "engine/net/car_release.h"

TEST_CASE("Release waits for the matching pose and velocity with a bounded fallback","[authority][drivex]") {
    net::ReleasePose p;
    CHECK_FALSE(p.ready(true,.025f));
    REQUIRE(p.receive(net::release_pose(42,123,1,{0,0,0},{1,0,0,0})));
    CHECK(p.ready(true,.005f));
    CHECK_FALSE(p.ready(false,.025f));
    CHECK(p.ready(false,.055f));
    glm::vec3 at(0);
    glm::quat q(1,0,0,0);
    p.take(at,q);
    CHECK_FALSE(p.ready(true,.001f));
}

TEST_CASE("Detached pieces use the sender's release pose exactly once","[netint][authority]") {
    const auto q=glm::angleAxis(1.7f,glm::normalize(glm::vec3(3,2,1)));
    for (int piece=0;piece<16;++piece) {
        auto e=net::release_pose(42,123,piece,{2,0,1},q);
        net::ReleasePose pose;
        const bool valid=piece!=0; // 1-11 are panels, 12-15 are wheels
        const auto final=net::release_pose(42,123,piece,{3,0,1},q,true);
        const auto info=crashfx::unpack_to(final.to);
        REQUIRE(crashfx::event_ok(info)==valid);
        CHECK(info.what==crashfx::kRestPose);
        CHECK_FALSE(pose.receive(final));
        REQUIRE(pose.receive(e)==valid);
        if (!valid) continue;
        glm::vec3 p(0);
        glm::quat rotation(1,0,0,0);
        pose.take(p,rotation);
        CHECK(glm::distance(p,glm::vec3(2,0,1))<.001f);
        CHECK(glm::dot(rotation,q)==Catch::Approx(1));
        REQUIRE(net::read_pose(final.a,final.b,final.v,p,rotation));
        CHECK(p==glm::vec3(3,0,1));
        CHECK_FALSE(net::read_pose(final.a,final.b,3.f,p,rotation));
        p.x=5;
        pose.take(p,rotation);
        CHECK(p.x==5);
        e.a[1]=100;
        REQUIRE(pose.receive(e));
        pose.take(p,rotation);
        CHECK(p.y==0);
        e.v=2;
        REQUIRE_FALSE(pose.receive(e));
    }
}


TEST_CASE("A stall across first contact is recovered only with real endpoints","[netint][authority]") {
    for (bool jump:{false,true}) {
        net::CrashAuthority host;
        int hits=0;
        for (int tick:{0,25,350,375,410}) {
            for (int i=0;i<2;++i) {
                net::CarState s;
                s.key=uint16_t(i+1); s.flags=net::kCarDriven;
                if (i) {
                    s.p[2]=tick<100 ? -4.85f+.023f*tick:-3.8f+.009f*(tick-350);
                    s.v[2]=tick<100 ? 23.f:9.f;
                    if (jump && tick==350) s.flags|=net::kCarTeleport;
                } else if (tick>=350) {
                    s.p[2]=.009f*(tick-350); s.v[2]=9.f;
                }
                host.record(i+1,tick,s,tick+55);
                host.geometry(s.key,{1500,1,2,0,0,1.3f});
            }
            host.update(tick+55,[&](const auto& d) {
                if (d.closing>0) { ++hits; REQUIRE(d.closing==Catch::Approx(23)); }
            });
            if (tick<100) CHECK(hits==0);
        }
        REQUIRE(hits==int(!jump));
    }
}


TEST_CASE("A post-impact packet retires the temporary visual correction smoothly","[authority][netint]") {
    const glm::vec2 error{.24f,.45f}, velocity{0,6};
    const auto predicted=car_crash::peer_visual_shift(error,velocity,.09f,-.04f);
    CHECK(predicted.x==0);
    CHECK(predicted.y==Catch::Approx(.45f));
    const auto partial=car_crash::peer_visual_shift(error,velocity,.09f,.05f);
    CHECK(partial.y==Catch::Approx(.225f));
    CHECK(car_crash::peer_visual_shift(error,velocity,.09f,.10f)==glm::vec2(0));
    CHECK(car_crash::peer_visual_shift(error,-velocity,.09f,0)==glm::vec2(0));
}


TEST_CASE("A rotating body's network origin follows its mass centre at render time","[netint][prediction][authority]") {
    const glm::vec3 centre(0,.82f,-1.23f), initial(250,40,-180);
    const glm::vec3 v(10,0,8), spin(.9f,1.3f,-.5f);
    net::CarBuffer b;
    b.set_centre(centre.y,centre.z);
    const auto at=[&](float t) {
        return glm::angleAxis(glm::length(spin)*t,glm::normalize(spin));
    };
    for (int i=0;i<32;++i) {
        const float t=i*.025f;
        const auto q=at(t);
        const auto origin=initial+t*v-q*centre;
        net::CarState s;
        s.flags=net::kCarDriven;
        s.key=17;
        for (int k=0;k<4;++k) s.q[k]=q[k];
        for (int k=0;k<3;++k) { s.p[k]=origin[k]; s.v[k]=v[k]; s.w[k]=spin[k]; }
        const double sent=i*25., render=sent+90.;
        if (i%5!=4) REQUIRE(b.add(sent,net::unpack_car(net::pack_car(s)),render));
        const auto o=b.present(render,25);
        const auto& p=o.s.p;
        const auto expected=initial+(t+.09f)*v-at(t+.09f)*centre;
        REQUIRE(glm::distance(glm::vec3(p[0],p[1],p[2]),expected)<.001f);
    }
    b.forget_sender();
    b.set_centre(0,0);
    net::CarState fresh;
    fresh.key=19;
    fresh.flags=net::kCarDriven;
    REQUIRE(b.add(900,fresh,920));
    const auto p=b.present(920,10).s;
    for (float x:p.p) CHECK(x==0);
}

TEST_CASE("Crash smoothing releases the old three-dimensional trajectory and resets after a jump","[netint][prediction]") {
    net::CarBuffer b;
    net::CarState s;
    s.flags=net::kCarDriven; s.key=1;
    s.v[2]=30;
    REQUIRE(b.add(0,s,75));
    b.present(75,10);
    s.p[2]=.75f; s.p[1]=.12f; s.v[2]=5; s.v[1]=1;
    REQUIRE(b.add(25,s,100));
    auto o=b.present(100,25).s;
    const auto ideal=b.sample(100).s;
    CHECK(std::hypot(o.p[2]-ideal.p[2],o.p[1]-ideal.p[1])<.026f);
    s.flags|=net::kCarTeleport;
    s.p[2]=100;
    REQUIRE(b.add(50,s,100));
    CHECK(b.last_impact_ms<0);
}


TEST_CASE("Only neighbouring driver histories become crash candidates at session capacity","[authority][netint]") {
    net::CrashAuthority host;
    constexpr int drivers=net::kMaxPlayers;
    int hits=0;
    for (int tick=0;tick<5;++tick) {
        for (int i=1;i<=drivers;++i) {
            net::CarState s;
            s.key=uint16_t(i);
            s.flags=net::kCarDriven;
            s.p[0]=float(i*50);
            if (i==drivers) {
                s.p[0]-=50;
                s.p[2]=5.f-.5f*tick;
                s.v[2]=-20;
            }
            host.record(i,tick*25,s,tick*25+50);
            host.geometry(s.key,{1500,1,2,0,0,1.5f});
        }
        host.update(tick*25+50,[&](const net::CrashDecision& d) {
            if (d.closing==0) return;
            CHECK(std::min(d.driver[0],d.driver[1])==drivers-1);
            CHECK(std::max(d.driver[0],d.driver[1])==drivers);
            ++hits;
        });
    }
    REQUIRE(hits==1);
    REQUIRE(host.nearby_pairs()==1);
    host.forget(drivers);
    REQUIRE(host.nearby_pairs()==0);
}


TEST_CASE("Post-impact separation can move the displayed origin without adding momentum","[authority][netint]") {
    net::CarBuffer b;
    net::CarState s;
    s.key=2; s.flags=net::kCarDriven; s.v[2]=30;
    REQUIRE(b.add(0,s,75));
    for (int i=1;i<=12;++i) {
        s.v[2]=10;
        s.p[0]=.6f*i*.025f;
        s.p[2]=i*.25f;
        REQUIRE(b.add(i*25,s,i*25+75));
    }
    const auto p=b.present(375,25);
    CHECK(p.s.p[0]==Catch::Approx(.225f).margin(.002));
    CHECK(p.s.v[0]==0);
    CHECK(p.s.v[2]==10);
    s.p[0]=20;
    s.flags|=net::kCarTeleport;
    REQUIRE(b.add(325,s,400));
    CHECK(b.present(400,25).s.p[0]==20);
}


TEST_CASE("Short post-impact pulses need corroboration before carrying the shell", "[netint][authority]") {
    net::CarBuffer b;
    net::CarState s;
    s.key=2; s.flags=net::kCarDriven; s.v[2]=30;
    REQUIRE(b.add(0,s,75));
    for (int i=1;i<=27;++i) {
        s.v[2]=10;
        s.p[2]=i*.1f;
        if (i==8 || i==14 || i==20 || i==26) s.p[0]+=.036f;
        REQUIRE(b.add(i*10,s,i*10+75));
        if (i==10) CHECK(b.drift[0]==0);
    }
    const auto p=b.present(345,10);
    CHECK(p.s.p[0]==Catch::Approx(.189f).margin(.005));
    CHECK(p.s.v[0]==0);
    s.p[0]+=1;
    REQUIRE(b.add(280,s,355));
    CHECK(b.drift[0]==0);
}

TEST_CASE("A close pass must overlap the real height and orientation of the car","[netint][authority]") {
    const net::CrashGeometry g{1400,1,2,0,0,1.4f};
    net::CarState a,b,c;
    b.p[2]=-10; c.p[2]=10;
    auto sweep=[&]{return net::CrashVolume::sweep(a,a,g,b,c,g);};
    CHECK(sweep()==Catch::Approx(.30f));
    b.p[1]=c.p[1]=1.41f;
    CHECK(sweep()<0);
    b.p[1]=c.p[1]=0;
    b.p[0]=c.p[0]=2.01f;
    CHECK(sweep()<0);
    // A rolls toward -X. Its roof now reaches farther out on the left,
    // while on the right a car can pass the exposed floor.
    a.q[2]=a.q[3]=std::sqrt(.5f);
    b.p[0]=c.p[0]=1.15f;
    CHECK(sweep()<0);
    b.p[0]=c.p[0]=-2.3f;
    CHECK(sweep()==Catch::Approx(.30f));
    b.p[0]=c.p[0]=0;
    b.p[1]=3.f; c.p[1]=0;
    CHECK(sweep()==Catch::Approx(2.f/3));
    // The descending car clears the far bumper before reaching roof height.
    b.p[1]=4;
    CHECK(sweep()<0);
}
