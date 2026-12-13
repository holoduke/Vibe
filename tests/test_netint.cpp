// LAN: what each player is told (2026-12-13, protocol 57; src/server/bits.h, replication.h, engine/net/car_interest.h).
// The bits on the wire, the numbers' error bounds, the fields that go only when they changed - over a link that
// loses packets and acknowledgements -, who counts as near, the rate's ceiling with nobody starved, an entity
// carried on along its way between two tellings, and the players' cars per client. Tag [netint].
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "engine/net/block_delta.h"
#include "engine/net/car_interest.h"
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
