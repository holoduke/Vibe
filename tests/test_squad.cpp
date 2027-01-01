// The armed people fight together (npc/squad.h, npc/combat_ai.h).
#include <catch2/catch_test_macros.hpp>

#include "npc/avoid.h"
#include "npc/combat_ai.h"

using namespace vibe::npc::combat;
using vibe::npc::CoverPoint;

TEST_CASE("squad: one runs while the others fire, half of them at most", "[squad][fight]") {
    Squad q;
    q.begin();
    const glm::vec3 at(0, 0, -30);
    for (int i = 0; i < 4; ++i) q.post({ i, 1u, glm::vec3(float(i) * 4, 0, 0), i == 0, i == 0, false, at });
    q.post({ 9, 2u, glm::vec3(0), true, true, false, at });                  // (another player's)
    q.post({ 10, 1u, glm::vec3(300, 0, 0), true, true, false, at });         // (out of earshot)
    q.begin();
    const Team t = q.look(1, 1u, glm::vec3(4, 0, 0));
    CHECK(t.mates == 3); CHECK(t.covering == 1); CHECK(t.running == 0);
    CHECK(t.told); CHECK(t.told_at == at);
    CHECK(t.may_run());
    CHECK_FALSE(q.look(0, 1u, glm::vec3(0)).may_run());                      // (nobody but himself fires)
    CHECK(q.look(0, 1u, glm::vec3(0)).side == 0);
    CHECK(t.side == 1); CHECK(q.look(2, 1u, glm::vec3(8, 0, 0)).side == 0); CHECK(q.look(3, 1u, glm::vec3(12, 0, 0)).side == -1);      // (each on the side he is on)
    CHECK(q.look(0, 1u, glm::vec3(0)).part == Part::Watch);                  // (the one who sees him keeps his eye on him)
    Team two; two.mates = 3; two.covering = 1; two.running = 2;
    CHECK_FALSE(two.may_run());
    CHECK(q.look(77, 5u, glm::vec3(0)).may_run());                           // (alone)
}

TEST_CASE("squad: nobody fires past one of his own, and in the open they part until there is room", "[squad][fight]") {
    const glm::vec3 foe(0, 0, -30);
    CHECK(Squad::between(glm::vec3(0), foe, glm::vec3(0.2f, 0, -2)));
    CHECK_FALSE(Squad::between(glm::vec3(0), foe, glm::vec3(1.2f, 0, -2)));      // (beside his line)
    CHECK_FALSE(Squad::between(glm::vec3(0), foe, glm::vec3(0, 0, 2)));          // (behind him)
    CHECK_FALSE(Squad::between(glm::vec3(0), foe, glm::vec3(0, -3, -6)));        // (down the slope: over his head)
    CHECK_FALSE(Squad::between(glm::vec3(0), foe, glm::vec3(0, 0, -30)));        // (beside the target itself)
    // Three who came round one corner, one behind the other, and nothing to hide behind.
    Squad q;
    Brain b[3];
    glm::vec3 p[3] = { { 0, 0, 0 }, { 0.3f, 0, 1.2f }, { -0.1f, 0, 2.4f } };
    bool past = false, kept = false;
    const float dt = 0.05f;
    for (float t = 0.0f; t < 6.0f; t += dt) {
        q.begin();
        glm::vec3 to[3];
        for (int i = 0; i < 3; ++i) {
            Sense s; s.hostile = s.sees = true; s.me = p[i]; s.target = foe; s.range = 60.0f;
            s.team = q.look(i, 1u, p[i], &foe);
            Order o = b[i].tick(s, dt);
            if (o.want_cover) { b[i].cover(nullptr); o = b[i].tick(s, 0.0f); }
            kept |= s.team.in_line;
            past |= o.may_fire && s.team.in_line;
            to[i] = o.move ? p[i] + glm::normalize(o.go - p[i]) * o.speed * dt : p[i];
            q.post({ i, 1u, p[i], true, o.may_fire, o.move && !o.sidestep, foe });
        }
        for (int i = 0; i < 3; ++i) p[i] = to[i];
    }
    CHECK(kept); CHECK_FALSE(past);
    for (int i = 0; i < 3; ++i) for (int j = i + 1; j < 3; ++j) CHECK(std::abs(p[i].x - p[j].x) > kTooNear);
    for (int i = 0; i < 3; ++i) CHECK_FALSE(q.look(i, 1u, p[i], &foe).in_line);
}

TEST_CASE("squad: he stays in his cover until somebody fires for him, then goes", "[squad][fight]") {
    Brain b;
    Sense s; s.hostile = s.sees = true; s.target = glm::vec3(0, 0, -30); s.team.mates = 2;
    CoverPoint c; c.pos = glm::vec3(0); c.normal = glm::vec3(0, 0, -1);
    b.tick(s, 0.02f); b.cover(&c);
    float t = 0;
    while (t < 12.5f) { b.tick(s, 0.05f); t += 0.05f; REQUIRE(b.st != State::Reposition); }
    s.team.covering = 1;
    for (int i = 0; i < 40 && b.st != State::Reposition; ++i) b.tick(s, 0.05f);
    CHECK(b.st == State::Reposition);
    CHECK(b.closer);
}

TEST_CASE("squad: down in cover he comes up when another runs, not when he is pinned", "[squad][fight]") {
    Brain b;
    Sense s; s.hostile = s.sees = true; s.target = glm::vec3(0, 0, -30); s.team.mates = 1;
    CoverPoint c; c.pos = glm::vec3(0); c.normal = glm::vec3(0, 0, -1);
    b.tick(s, 0.02f); b.cover(&c); b.tick(s, 0.02f);
    REQUIRE(b.st == State::Fire); REQUIRE_FALSE(b.up);
    s.team.running = 1;
    CHECK(b.tick(s, 0.02f).may_fire);
    b.up = false; b.phase = 2.0f; b.suppress = 0.9f;
    CHECK_FALSE(b.tick(s, 0.02f).may_fire);
}

TEST_CASE("squad: he goes round on his own side and forward when that is his part", "[squad][fight]") {
    const glm::vec3 me(0, 0, 0), foe(0, 0, -30);
    auto at = [&](glm::vec3 p) { CoverPoint c; c.pos = p; c.normal = glm::normalize(foe - p); return c; };
    const CoverPoint left = at({ -16, 0, -17 }), right = at({ 16, 0, -17 });
    const float l = cover_score(left, me, foe, 60, true, nullptr, -1), r = cover_score(right, me, foe, 60, true, nullptr, -1);
    CHECK(std::abs(l - r) > 3.0f);
    CHECK((l > r) == (cover_score(left, me, foe, 60, true, nullptr, 1) < cover_score(right, me, foe, 60, true, nullptr, 1)));
    const CoverPoint ahead = at({ 2, 0, -10 }), here = at({ 2, 0, 1 });
    CHECK(cover_score(ahead, me, foe, 60, false) < cover_score(here, me, foe, 60, false));
    CHECK(cover_score(ahead, me, foe, 60, false, nullptr, 0, true) > cover_score(here, me, foe, 60, false, nullptr, 0, true));
}

TEST_CASE("squad: on the run he fires ahead and aside, and sprints when the target is behind him", "[squad][fight]") {
    for (const bool away : { false, true }) {
        Brain b;
        Sense s; s.hostile = s.sees = s.run_fire = true; s.target = glm::vec3(0, 0, -30);
        CoverPoint c; c.pos = glm::vec3(0, 0, away ? 10.0f : -10.0f); c.normal = glm::vec3(0, 0, -1);
        b.tick(s, 0.02f); b.cover(&c);
        const Order o = b.tick(s, 0.02f);
        CHECK(o.move); CHECK(o.may_fire == !away); CHECK(o.speed == (away ? kSprintV : kRunV));
    }
}

TEST_CASE("squad: behind a trunk he keeps it between them as the target walks round", "[squad][fight]") {
    Brain b;
    Sense s; s.hostile = s.sees = true; s.target = glm::vec3(0, 0, -20);
    CoverPoint c; c.round = 0.7f; c.low = false; c.normal = glm::vec3(0, 0, -1); c.pos = glm::vec3(0, 0, 0.7f); c.step = glm::vec3(0.85f, 0, 0);
    s.me = c.pos;
    b.tick(s, 0.02f); b.cover(&c); b.tick(s, 0.02f);
    for (int i = 0; i < 60; ++i) {
        const float a = float(i) * 0.025f;
        s.target = glm::vec3(20 * std::sin(a), 0, -20 * std::cos(a));
        const Order o = b.tick(s, 0.02f);
        if (o.move) s.me = o.go;
        if (b.st != State::Fire) break;
    }
    REQUIRE(b.st == State::Fire);
    const glm::vec3 to = glm::normalize(s.target);
    CHECK(glm::dot(b.cover_at.pos, to) < -0.62f);                            // (on the far side of the trunk, at its middle: 0)
    CHECK(std::abs(glm::length(b.cover_at.step) - 0.85f) < 0.01f);
}

#include "npc/escape_plan.h"

TEST_CASE("crowd: somebody who runs gets behind the nearest car or tree that hides him and is free", "[squad][crowd]") {
    using namespace vibe::npc;
    const glm::vec3 me(0), gun(0, 0, -25);
    escape::Choice plan(me, gun, 0.0f, 1u, 1u);
    std::vector<CoverPoint> spots;
    trunk_cover(glm::vec3(6, 0, 3), 0.4f, spots);
    trunk_cover(glm::vec3(-14, 0, 6), 0.4f, spots);
    const auto yes = [](auto&&...) { return true; };
    const int k = escape::hiding_spot(plan, me, spots, yes, yes);
    REQUIRE(k >= 0); REQUIRE(k < 12);
    CHECK(glm::dot(glm::normalize(gun - spots[size_t(k)].pos), spots[size_t(k)].normal) > 0.9f);      // (the trunk between them)
    plan.claim(spots[size_t(k)].pos);
    CHECK(escape::hiding_spot(plan, me, spots, yes, yes) != k);                                       // (taken)
    CHECK(escape::hiding_spot(plan, me, spots, yes, [](const CoverPoint&) { return false; }) == -1);
    std::vector<CoverPoint> at_him;
    trunk_cover(glm::vec3(0, 0, -14), 0.4f, at_him);
    CHECK(escape::hiding_spot(plan, me, at_him, yes, yes) == -1);                                     // (not toward the gun)
}

#include "engine/impact_audio.h"
TEST_CASE("impact: somebody hit sounds by where he is hit", "[impact_audio]") {
    using namespace vibe::impact_audio;
    CHECK(body(true, false, true) == Head); CHECK(body(false, true, true) == Vest);
    CHECK(body(false, true, false) == Flesh); CHECK(body(false, false, true) == Flesh);
}

TEST_CASE("squad: no better place - he keeps the cover he has; he does not run to and fro", "[squad][fight]") {
    Brain b;
    Sense s; s.hostile = s.sees = true; s.target = glm::vec3(0, 0, -30);
    CoverPoint c; c.pos = glm::vec3(0); c.normal = glm::vec3(0, 0, -1);
    b.tick(s, 0.02f); b.cover(&c);
    for (int i = 0; i < 400 && b.st != State::Reposition; ++i) b.tick(s, 0.05f);
    REQUIRE(b.st == State::Reposition);
    CHECK(b.was_at(c.pos)); CHECK_FALSE(b.was_at(glm::vec3(5, 0, 0)));
    b.cover(nullptr);
    CHECK(b.st == State::Fire); CHECK(b.in_cover(s.me));
    CoverPoint tree = c; tree.round = 0.7f; tree.normal = glm::normalize(glm::vec3(0.6f, 0, -1));
    CHECK(cover_score(tree, s.me, s.target, 60, false) < -1e8f);             // (beside a trunk, not behind it)
}

TEST_CASE("cover: behind a wheel, the bonnet or the boot to fire over, a van's corner to lean round", "[squad][fight]") {
    std::vector<CoverPoint> c;
    vibe::npc::car_cover(glm::vec3(0), 0.0f, 2.3f, 0.95f, 0.95f, 1.05f, 7, c);      // (the nose to -Z)
    vibe::npc::car_cover(glm::vec3(20, 0, 0), 0.0f, 2.3f, 0.95f, 2.1f, 2.3f, 8, c);
    REQUIRE(c.size() == 16);
    for (const CoverPoint& p : c) {
        const bool van = p.vehicle == 8;
        const glm::vec3 at = p.pos - glm::vec3(van ? 20.0f : 0.0f, 0.0f, 0.0f);
        CHECK((std::abs(at.x) > 0.95f + 0.3f || std::abs(at.z) > 2.3f + 0.3f));           // (outside the car, not in it ...)
        CHECK(std::abs(at.x) < 0.95f + 0.6f); CHECK(std::abs(at.z) < 2.3f + 0.6f);        // (... and right beside it)
        CHECK(p.over == !van); CHECK(p.low);
        CHECK(glm::dot(p.normal, glm::normalize(-at)) > 0.0f);                            // (the car before him)
        CHECK(std::abs(glm::dot(p.normal, p.step)) < 1e-4f);                              // (the step goes along the car, past its corner)
        const glm::vec3 out = at + p.step;
        CHECK((std::abs(out.x) > 0.95f || std::abs(out.z) > 2.3f));
        CHECK(p.top == (at.z < 0.0f ? (van ? 2.1f : 0.95f) : (van ? 2.3f : 1.05f)));
        // the car stands between him and somebody straight across it, not somebody on his own side
        CHECK(vibe::npc::covers(p, { p.normal.x, p.normal.z }));
        CHECK_FALSE(vibe::npc::covers(p, { -p.normal.x, -p.normal.z }));
        // ... and past the corner it ends sooner than along the car
        const glm::vec3 s = glm::normalize(p.step), past = glm::normalize(p.normal + s), along = glm::normalize(p.normal - s);
        CHECK_FALSE(vibe::npc::covers(p, { past.x, past.z })); CHECK(vibe::npc::covers(p, { along.x, along.z }));
    }
}

TEST_CASE("cover: how he holds himself - down, over, round the corner", "[squad][fight]") {
    CHECK(over(0.95f) == Stance::Over); CHECK(over(1.15f) == Stance::OverHigh); CHECK(over(1.6f) == Stance::None);
    // his eye is over what he fires over, and under it when he is down
    for (float top : { 0.82f, 0.95f, 1.05f, 1.12f, 1.20f }) {
        const Stance s = over(top);
        CHECK(eye_of(s) > top + 0.10f); CHECK(eye_of(s) < 1.55f);
        const Hold h = hold_of(s, true, false, false);
        CHECK(1.58f - 0.56f * h.crouch - h.deep < 0.95f);
    }
    CHECK(hold_of(Stance::Left, false, true, false).lean < -0.3f); CHECK(hold_of(Stance::LowRight, false, true, false).lean > 0.3f);
    CHECK(hold_of(Stance::LowRight, false, false, false).lean == 0.0f);      // (no lean before he aims)
    // on the run his hips stay up - under 0.5 or he sneaks at a run's pace, shot past or not - and his trunk goes forward
    for (int i = 0; i < 8; ++i) {
        const Hold r = hold_of(Stance(i), false, false, true), d = ducked(r, true);
        CHECK(r.crouch < 0.12f); CHECK(d.crouch < 0.12f); CHECK(r.stoop > 0.05f); CHECK(d.stoop > r.stoop); CHECK(d.stoop < 0.65f);
    }
}

TEST_CASE("squad: behind a car he comes up over it and round its corner, by turns, and is down in between", "[squad][fight]") {
    std::vector<CoverPoint> c;
    vibe::npc::car_cover(glm::vec3(0), 1.5708f, 2.3f, 0.95f, 0.95f, 1.05f, 7, c);      // (across the line of fire)
    Brain b;
    Sense s; s.hostile = s.sees = true; s.target = glm::vec3(0, 0, -25);
    b.tick(s, 0.02f);
    const CoverPoint* mine = nullptr;
    for (const CoverPoint& p : c) if (p.normal.z < -0.9f) mine = &p;
    REQUIRE(mine);
    s.me = mine->pos; b.cover(mine);
    int over_it = 0, round_it = 0, down = 0;
    for (int i = 0; i < 50 * 40; ++i) {
        const Order o = b.tick(s, 0.02f);
        if (o.move) { const glm::vec3 d = o.go - s.me; const float l = glm::length(d); if (l > 1e-3f) s.me += d / l * std::min(l, o.speed * 0.02f); }
        if (b.st != State::Fire) { s.me = mine->pos; continue; }
        if (!b.up) ++down;
        else if (o.stance == Stance::Over) ++over_it;
        else if (o.stance == Stance::LowLeft || o.stance == Stance::LowRight) ++round_it;
    }
    CHECK(over_it > 100); CHECK(round_it > 100); CHECK(down > 200);
}

TEST_CASE("who steps and is pushed back stands still, and walks on when he gets on", "[squad][fight]") {
    vibe::npc::HeldUp h;
    glm::vec2 at(0.0f);
    const float dt = 1.0f / 60.0f;
    int ran = 0;
    for (int i = 0; i < 60; ++i) { if (!h.tick(at, dt)) ++ran; h.stepped(at, 0.07f); }      // (a car's side: back where he was each time)
    CHECK(ran < 14);
    CHECK(h.on);
    for (int i = 0; i < 20; ++i) { h.tick(at, dt); h.stepped(at, 0.002f); at.x += 0.002f; }
    CHECK_FALSE(h.on);
    for (int i = 0; i < 60; ++i) { CHECK_FALSE(h.tick(at, dt)); h.stepped(at, 0.07f); at.x += 0.06f; }      // (a free run, a little pushed aside)
}

TEST_CASE("a round past his head makes him duck, one fired beside him or the other way does not", "[squad]") {
    namespace cb = vibe::npc::combat;
    const glm::vec3 eye(0.0f, 1.6f, 0.0f), o(20.0f, 1.6f, 0.0f);
    CHECK(cb::passes_by(o, { -1.0f, 0.0f, 0.0f }, eye) < 1e-4f);
    const float off = cb::passes_by(o + glm::vec3(0.0f, 0.0f, 0.7f), { -1.0f, 0.0f, 0.0f }, eye);
    CHECK(off > 0.69f); CHECK(off < cb::kDuckNear);
    CHECK(cb::passes_by(o, { 1.0f, 0.0f, 0.0f }, eye) < 0.0f);
    CHECK(cb::passes_by(eye + glm::vec3(0.5f, 0.0f, 0.0f), { -1.0f, 0.0f, 0.0f }, eye) < 0.0f);
    for (int i = 0; i < 7; ++i) {
        const auto h = cb::hold_of(cb::Stance(i), false, true, false), d = cb::ducked(h);
        CHECK(d.crouch >= h.crouch); CHECK(d.crouch <= 1.0f); CHECK(d.deep > h.deep); CHECK(d.lean == h.lean);
    }
}

TEST_CASE("pinned behind a bonnet he stays down and fires with the gun alone over it, badly", "[squad][fight]") {
    std::vector<CoverPoint> c;
    vibe::npc::car_cover(glm::vec3(0), 1.5708f, 2.3f, 0.95f, 0.95f, 1.05f, 7, c);
    const CoverPoint* mine = nullptr;
    for (const CoverPoint& p : c) if (p.normal.z < -0.9f && p.over) mine = &p;
    REQUIRE(mine);
    for (const bool under_fire : { true, false }) {
        Brain b;
        Sense s; s.hostile = s.sees = true; s.target = glm::vec3(0, 0, -25);
        b.tick(s, 0.02f);
        s.me = mine->pos; b.cover(mine);
        int gun_only = 0, upright = 0;
        for (int i = 0; i < 50 * 40; ++i) {
            s.heard = under_fire && i % 50 == 0; s.heard_at = s.target;      // (a shot a second, close by)
            if (s.heard) b.shot_near();
            s.sees = !(b.st == State::Fire && !b.up) && !b.blind;      // (down he does not see him)
            const Order o = b.tick(s, 0.02f);
            if (o.want_cover) b.cover(mine);
            if (b.st != State::Fire) { s.me = mine->pos; continue; }
            s.me = o.sidestep ? o.go : s.me;
            if (o.stance == Stance::Blind) { ++gun_only; CHECK(o.crouch); CHECK(o.may_fire); CHECK(o.aim_k <= vibe::npc::combat::kBlindAim); }
            else if (b.up) ++upright;
            CHECK(o.blind == (o.stance == Stance::Blind));
        }
        if (under_fire) CHECK(gun_only > 50); else CHECK(gun_only == 0);
        if (!under_fire) CHECK(upright > 200);
    }
}

TEST_CASE("a run in a fight goes round the others, and two who meet pass each other", "[squad][fight]") {
    using vibe::npc::run_round;
    const auto step = [](glm::vec2& p, glm::vec2 to, const glm::vec2* men, int n) {
        const glm::vec2 d = to - p; const float L = glm::length(d);
        if (L < 0.25f) return true;
        p += run_round(p, d / L, L, men, n) * std::min(3.8f / 60.0f, L);
        return false;
    };
    // past two who stand on his line: never nearer than half a metre, and he gets there, hardly later
    for (float off : { 0.0f, 0.05f, -0.2f, 0.5f }) {
        glm::vec2 p(0.0f), to(9.0f, 0.0f);
        const glm::vec2 men[2] = { { 3.0f, off }, { 6.0f, -off } };
        float near_by = 1e9f; int f = 0;
        for (; f < 400 && !step(p, to, men, 2); ++f) for (const glm::vec2& m : men) near_by = std::min(near_by, glm::length(p - m));
        CHECK(f < 200); CHECK(near_by > 0.5f);
    }
    // two who run at each other
    glm::vec2 a(0.0f), b(8.0f, 0.02f);
    float near_by = 1e9f; int f = 0; bool da = false, db = false;
    for (; f < 400 && !(da && db); ++f) { const glm::vec2 a0 = a; da = step(a, { 8.0f, 0.0f }, &b, 1); db = step(b, { 0.0f, 0.0f }, &a0, 1); near_by = std::min(near_by, glm::length(a - b)); }
    CHECK(f < 200); CHECK(near_by > 0.5f);
    // somebody in his place: he stops before him
    const glm::vec2 there(5.0f, 0.1f);
    glm::vec2 p(0.0f);
    for (int i = 0; i < 300; ++i) step(p, { 5.0f, 0.0f }, &there, 1);
    CHECK(glm::length(p - there) > 0.5f);
}
